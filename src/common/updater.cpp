#include "updater.hpp"
#include "http.hpp"
#include "ipc.hpp"
#include "os_utils.hpp"
#include "common/version.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace osmv::updater {

namespace {

using json = nlohmann::json;

std::string trim_copy(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::string to_lower_copy(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

bool parse_nonneg_int(const std::string& s, int& out) {
    if (s.empty()) return false;
    uint64_t val = 0;
    for (char ch : s) {
        if (!std::isdigit(static_cast<unsigned char>(ch))) return false;
        val = val * 10 + static_cast<uint64_t>(ch - '0');
        if (val > 999999) return false;
    }
    out = static_cast<int>(val);
    return true;
}

uint32_t current_pid() {
#ifdef _WIN32
    return static_cast<uint32_t>(GetCurrentProcessId());
#else
    return static_cast<uint32_t>(getpid());
#endif
}

void wait_for_pid_exit(uint32_t pid, int max_wait_ms) {
    if (pid == 0) return;
#ifdef _WIN32
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (h) {
        WaitForSingleObject(h, static_cast<DWORD>(max_wait_ms));
        CloseHandle(h);
    }
#else
    int waited = 0;
    while (waited < max_wait_ms) {
        if (kill(static_cast<pid_t>(pid), 0) != 0) break;
        os::sleep_ms(100);
        waited += 100;
    }
#endif
}

#ifdef _WIN32
bool run_hidden_process_wait(const std::wstring& exe_name, const std::wstring& cmd_line, int timeout_ms, DWORD& exit_code) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring mutable_cmd = cmd_line;
    if (!CreateProcessW(exe_name.empty() ? nullptr : exe_name.c_str(),
                        mutable_cmd.data(),
                        nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &si, &pi)) {
        return false;
    }
    DWORD wait_rc = WaitForSingleObject(pi.hProcess, static_cast<DWORD>(timeout_ms));
    bool ok = (wait_rc == WAIT_OBJECT_0);
    if (ok) {
        GetExitCodeProcess(pi.hProcess, &exit_code);
    } else {
        TerminateProcess(pi.hProcess, 1);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return ok;
}

std::wstring quote_win_arg(const std::wstring& arg) {
    std::wstring out = L"\"";
    for (size_t i = 0;; ++i) {
        size_t bs = 0;
        while (i < arg.size() && arg[i] == L'\\') {
            ++bs;
            ++i;
        }
        if (i == arg.size()) {
            out.append(bs * 2, L'\\');
            break;
        }
        if (arg[i] == L'"') {
            out.append(bs * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(bs, L'\\');
            out.push_back(arg[i]);
        }
    }
    out.push_back(L'"');
    return out;
}
#endif

// FIPS 180-4 SHA-256 implementation
class Sha256 {
public:
    Sha256() { reset(); }

    void reset() {
        state_ = {
            0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
            0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
        };
        bit_len_ = 0;
        buf_len_ = 0;
    }

    void update(const uint8_t* data, size_t len) {
        for (size_t i = 0; i < len; ++i) {
            buf_[buf_len_++] = data[i];
            if (buf_len_ == 64) {
                transform(buf_.data());
                bit_len_ += 512;
                buf_len_ = 0;
            }
        }
    }

    std::string final_hex() {
        size_t i = buf_len_;
        if (buf_len_ < 56) {
            buf_[i++] = 0x80;
            while (i < 56) buf_[i++] = 0x00;
        } else {
            buf_[i++] = 0x80;
            while (i < 64) buf_[i++] = 0x00;
            transform(buf_.data());
            std::fill(buf_.begin(), buf_.begin() + 56, 0x00);
        }

        bit_len_ += static_cast<uint64_t>(buf_len_) * 8ULL;
        for (int b = 0; b < 8; ++b) {
            buf_[63 - b] = static_cast<uint8_t>((bit_len_ >> (b * 8)) & 0xFFu);
        }
        transform(buf_.data());

        static constexpr char kHex[] = "0123456789abcdef";
        std::string out;
        out.reserve(64);
        for (uint32_t w : state_) {
            for (int shift = 28; shift >= 0; shift -= 4) {
                out.push_back(kHex[(w >> shift) & 0x0Fu]);
            }
        }
        return out;
    }

private:
    static inline uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

    void transform(const uint8_t block[64]) {
        static constexpr std::array<uint32_t, 64> kK = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
        };

        std::array<uint32_t, 64> w{};
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
                   (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(block[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
        uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t temp1 = h + S1 + ch + kK[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t temp2 = S0 + maj;

            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
        state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
    }

    std::array<uint32_t, 8> state_{};
    std::array<uint8_t, 64> buf_{};
    uint64_t bit_len_ = 0;
    size_t buf_len_ = 0;
};

bool copy_single_file_safe(const std::filesystem::path& src,
                           const std::filesystem::path& dst,
                           bool is_executable,
                           std::string& out_error) {
    std::error_code ec;
    if (!std::filesystem::exists(src, ec) || !std::filesystem::is_regular_file(src, ec)) {
        out_error = "Missing source file: " + os::path_to_utf8(src);
        return false;
    }
    if (dst.has_parent_path()) {
        std::filesystem::create_directories(dst.parent_path(), ec);
    }

#ifdef _WIN32
    (void)is_executable;
    for (int attempt = 0; attempt < 40; ++attempt) {
        if (CopyFileW(src.wstring().c_str(), dst.wstring().c_str(), FALSE)) {
            return true;
        }
        DWORD err = GetLastError();
        if (attempt >= 10 && dst.filename() == L"OSMV.exe") {
            std::filesystem::path backup = dst;
            backup += L".old";
            MoveFileExW(dst.wstring().c_str(), backup.wstring().c_str(), MOVEFILE_REPLACE_EXISTING);
            if (CopyFileW(src.wstring().c_str(), dst.wstring().c_str(), FALSE)) {
                return true;
            }
        }
        if (err != ERROR_SHARING_VIOLATION && err != ERROR_ACCESS_DENIED && err != ERROR_LOCK_VIOLATION) {
            break;
        }
        os::sleep_ms(200);
    }
    out_error = "Failed to replace " + os::path_to_utf8(dst) + " (err " + std::to_string(GetLastError()) + ")";
    return false;
#else
    std::filesystem::path tmp = dst;
    tmp += ".tmp";
    std::filesystem::remove(tmp, ec);
    if (!std::filesystem::copy_file(src, tmp, std::filesystem::copy_options::overwrite_existing, ec)) {
        out_error = "Failed to copy " + os::path_to_utf8(src) + ": " + ec.message();
        return false;
    }
    if (is_executable) {
        std::filesystem::permissions(
            tmp,
            std::filesystem::perms::owner_all |
                std::filesystem::perms::group_read | std::filesystem::perms::group_exec |
                std::filesystem::perms::others_read | std::filesystem::perms::others_exec,
            std::filesystem::perm_options::replace,
            ec);
    }
    std::filesystem::rename(tmp, dst, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        out_error = "Failed to finalize " + os::path_to_utf8(dst) + ": " + ec.message();
        return false;
    }
    return true;
#endif
}

std::vector<std::pair<std::string, std::string>> github_api_headers() {
    return {
        {"Accept", "application/vnd.github+json"},
        {"X-GitHub-Api-Version", "2022-11-28"}
    };
}

} // namespace

SemVer parse_semver(const std::string& tag) {
    SemVer v;
    std::string s = trim_copy(tag);
    if (s.empty()) return v;
    if (s[0] == 'v' || s[0] == 'V') s.erase(s.begin());

    auto plus_pos = s.find('+');
    if (plus_pos != std::string::npos) s.resize(plus_pos);

    auto dash_pos = s.find('-');
    if (dash_pos != std::string::npos) {
        v.prerelease = s.substr(dash_pos + 1);
        s.resize(dash_pos);
    }

    auto dot1 = s.find('.');
    if (dot1 == std::string::npos) return v;
    auto dot2 = s.find('.', dot1 + 1);
    if (dot2 == std::string::npos) return v;
    if (s.find('.', dot2 + 1) != std::string::npos) return v;

    if (!parse_nonneg_int(s.substr(0, dot1), v.major)) return v;
    if (!parse_nonneg_int(s.substr(dot1 + 1, dot2 - dot1 - 1), v.minor)) return v;
    if (!parse_nonneg_int(s.substr(dot2 + 1), v.patch)) return v;
    v.valid = true;
    return v;
}

SemVer current_version() {
    SemVer v;
    v.major = OSMV_VERSION_MAJOR;
    v.minor = OSMV_VERSION_MINOR;
    v.patch = OSMV_VERSION_PATCH;
    v.valid = true;
    return v;
}

bool is_newer_version(const SemVer& candidate, const SemVer& current) {
    if (!candidate.valid || !current.valid) return false;
    if (!candidate.prerelease.empty()) {
        if (current.prerelease.empty()) return false;
        if (candidate.major != current.major || candidate.minor != current.minor || candidate.patch != current.patch) {
            return false;
        }
        return candidate.prerelease > current.prerelease;
    }
    if (candidate.major != current.major) return candidate.major > current.major;
    if (candidate.minor != current.minor) return candidate.minor > current.minor;
    if (candidate.patch != current.patch) return candidate.patch > current.patch;
    return !current.prerelease.empty();
}

std::string current_platform_asset_suffix() {
#ifdef _WIN32
    return "_win.zip";
#elif defined(__APPLE__)
    return "_macos.tar.gz";
#else
    return "_linux.tar.gz";
#endif
}

bool parse_github_release_json(const std::string& json_str,
                               const std::string& platform_suffix,
                               ReleaseInfo& out,
                               std::string& out_error) {
    out = {};
    try {
        json j = json::parse(json_str);
        if (!j.is_object()) {
            out_error = "Invalid GitHub release payload";
            return false;
        }
        if (j.value("draft", false) || j.value("prerelease", false)) {
            out_error = "Latest release is a draft or prerelease";
            return false;
        }

        out.tag_name = j.value("tag_name", "");
        out.version = parse_semver(out.tag_name);
        if (!out.version.valid) {
            out_error = "Invalid release tag version: " + out.tag_name;
            return false;
        }
        out.release_name = j.value("name", out.tag_name);
        out.html_url = j.value("html_url", kGithubReleasesPage);
        out.release_notes = j.value("body", "");
        out.published_at = j.value("published_at", "");

        if (j.contains("assets") && j["assets"].is_array()) {
            for (const auto& a : j["assets"]) {
                if (!a.is_object()) continue;
                std::string name = a.value("name", "");
                std::string url = a.value("browser_download_url", "");
                if (name.empty() || url.empty()) continue;

                if (name == "SHA256SUMS.txt") {
                    out.sha256sums_url = url;
                } else if (name.size() >= platform_suffix.size() &&
                           name.compare(name.size() - platform_suffix.size(), platform_suffix.size(), platform_suffix) == 0) {
                    out.asset_name = name;
                    out.asset_url = url;
                    out.asset_size = a.value("size", uint64_t{0});
                }
            }
        }

        if (out.asset_url.empty()) {
            out_error = "No release asset found for platform (" + platform_suffix + ")";
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        out_error = std::string("JSON parse error: ") + e.what();
        return false;
    }
}

std::string sha256_bytes(const uint8_t* data, size_t len) {
    Sha256 ctx;
    if (data && len > 0) ctx.update(data, len);
    return ctx.final_hex();
}

std::string sha256_file(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    Sha256 ctx;
    std::array<uint8_t, 65536> buf{};
    while (f) {
        f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        std::streamsize got = f.gcount();
        if (got > 0) ctx.update(buf.data(), static_cast<size_t>(got));
    }
    return ctx.final_hex();
}

std::string find_expected_sha256(const std::string& sums_text, const std::string& filename) {
    std::istringstream iss(sums_text);
    std::string line;
    std::string target_base = std::filesystem::path(filename).filename().string();

    while (std::getline(iss, line)) {
        line = trim_copy(line);
        if (line.size() < 66) continue;
        std::string hex_part = line.substr(0, 64);
        bool hex_ok = true;
        for (char ch : hex_part) {
            if (!std::isxdigit(static_cast<unsigned char>(ch))) {
                hex_ok = false;
                break;
            }
        }
        if (!hex_ok) continue;
        if (!std::isspace(static_cast<unsigned char>(line[64]))) continue;

        std::string fname = trim_copy(line.substr(65));
        if (!fname.empty() && fname[0] == '*') fname.erase(fname.begin());
        std::string fname_base = std::filesystem::path(fname).filename().string();
        if (fname == filename || fname_base == target_base) {
            return to_lower_copy(hex_part);
        }
    }
    return {};
}

bool is_install_dir_writable(const std::filesystem::path& install_dir) {
    std::error_code ec;
    if (!std::filesystem::exists(install_dir, ec)) return false;
    std::filesystem::path probe = install_dir / ".osmv_write_probe.tmp";
    {
        std::ofstream f(probe, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << "ok";
        if (!f.good()) {
            f.close();
            std::filesystem::remove(probe, ec);
            return false;
        }
    }
    std::filesystem::remove(probe, ec);
    return true;
}

bool extract_release_archive(const std::filesystem::path& archive_path,
                             const std::filesystem::path& extract_dir,
                             std::string& out_error) {
    std::error_code ec;
    std::filesystem::remove_all(extract_dir, ec);
    std::filesystem::create_directories(extract_dir, ec);
    if (ec) {
        out_error = "Cannot create extraction directory: " + ec.message();
        return false;
    }

#ifdef _WIN32
    std::wstring tar_cmd = L"tar.exe -xf " + quote_win_arg(archive_path.wstring()) +
                           L" -C " + quote_win_arg(extract_dir.wstring());
    DWORD exit_code = 1;
    if (run_hidden_process_wait(L"", tar_cmd, 60000, exit_code) && exit_code == 0) {
        return true;
    }

    auto esc_ps = [](const std::wstring& w) {
        std::wstring res;
        res.reserve(w.size() + 8);
        for (wchar_t ch : w) {
            if (ch == L'\'') res += L"''";
            else res.push_back(ch);
        }
        return res;
    };
    std::wstring ps_cmd = L"powershell.exe -NoProfile -NonInteractive -Command \"Expand-Archive -LiteralPath '" +
                          esc_ps(archive_path.wstring()) + L"' -DestinationPath '" +
                          esc_ps(extract_dir.wstring()) + L"' -Force\"";
    if (run_hidden_process_wait(L"", ps_cmd, 60000, exit_code) && exit_code == 0) {
        return true;
    }
    out_error = "Failed to extract update archive (tar/Expand-Archive failed)";
    return false;
#else
    pid_t pid = fork();
    if (pid < 0) {
        out_error = "fork() failed while extracting archive";
        return false;
    }
    if (pid == 0) {
        std::string arc = archive_path.string();
        std::string dst = extract_dir.string();
        const char* flag = (arc.size() >= 7 && arc.compare(arc.size() - 7, 7, ".tar.gz") == 0) ? "-xzf" : "-xf";
        const char* argv[] = {"tar", flag, arc.c_str(), "-C", dst.c_str(), nullptr};
        execvp("tar", const_cast<char* const*>(argv));
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        out_error = "tar extraction failed";
        return false;
    }
    return true;
#endif
}

std::filesystem::path locate_extracted_root(const std::filesystem::path& extract_dir) {
    std::error_code ec;
    std::vector<std::filesystem::path> dirs;
    int files = 0;
    for (const auto& entry : std::filesystem::directory_iterator(extract_dir, ec)) {
        std::string name = entry.path().filename().string();
        if (name == "__MACOSX" || name.rfind("._", 0) == 0) continue;
        if (entry.is_directory(ec)) dirs.push_back(entry.path());
        else if (entry.is_regular_file(ec)) ++files;
    }
    if (files == 0 && dirs.size() == 1) {
        return dirs[0];
    }
    return extract_dir;
}

bool copy_staged_update_files(const std::filesystem::path& payload_root,
                              const std::filesystem::path& install_dir,
                              std::string& out_error) {
    std::error_code ec;
    if (!std::filesystem::exists(payload_root, ec)) {
        out_error = "Staged payload directory missing";
        return false;
    }
    std::filesystem::create_directories(install_dir, ec);

    // 1. Executables
#ifdef _WIN32
    if (!copy_single_file_safe(payload_root / "OSMV.exe", install_dir / "OSMV.exe", true, out_error)) {
        return false;
    }
#else
    if (!copy_single_file_safe(payload_root / "osmv", install_dir / "osmv", true, out_error)) {
        return false;
    }
    if (!copy_single_file_safe(payload_root / "osmv-gui", install_dir / "osmv-gui", true, out_error)) {
        return false;
    }
#endif

    // 2. Top-level documentation (optional, overwrite if present in release)
    static constexpr const char* kDocFiles[] = {
        "LICENSE", "README.md", "TROUBLESHOOTING.md", "CHANGELOG.md"
    };
    for (const char* doc : kDocFiles) {
        if (std::filesystem::exists(payload_root / doc, ec)) {
            if (!copy_single_file_safe(payload_root / doc, install_dir / doc, false, out_error)) {
                return false;
            }
        }
    }

    // 3. Static shared/ overlay files ONLY (never touch dynamic_text, settings, or widget_config)
    static constexpr const char* kSharedStaticFiles[] = {
        "index.html", "preview.html", "style.css", "widget.js"
    };
    for (const char* sf : kSharedStaticFiles) {
        std::filesystem::path src = payload_root / "shared" / sf;
        if (std::filesystem::exists(src, ec)) {
            if (!copy_single_file_safe(src, install_dir / "shared" / sf, false, out_error)) {
                return false;
            }
        }
    }

    // 4. Linux desktop/icon assets if present
    static constexpr const char* kLinuxAssets[] = {
        "io.github.streammusicviewer.OSMV.desktop",
        "io.github.streammusicviewer.OSMV.png"
    };
    for (const char* lf : kLinuxAssets) {
        std::filesystem::path src = payload_root / "linux" / lf;
        if (std::filesystem::exists(src, ec)) {
            if (!copy_single_file_safe(src, install_dir / "linux" / lf, false, out_error)) {
                return false;
            }
        }
    }

    return true;
}

bool launch_apply_update_helper(const std::filesystem::path& payload_root,
                                const std::filesystem::path& install_dir,
                                std::string& out_error) {
    std::error_code ec;
#ifdef _WIN32
    std::filesystem::path helper_exe = payload_root / "OSMV.exe";
#else
    std::filesystem::path helper_exe = payload_root / "osmv";
#endif
    if (!std::filesystem::exists(helper_exe, ec)) {
        out_error = "Staged executable missing: " + os::path_to_utf8(helper_exe);
        return false;
    }

#ifndef _WIN32
    std::filesystem::permissions(
        helper_exe,
        std::filesystem::perms::owner_all |
            std::filesystem::perms::group_read | std::filesystem::perms::group_exec |
            std::filesystem::perms::others_read | std::filesystem::perms::others_exec,
        std::filesystem::perm_options::replace,
        ec);
#endif

    // Ask running daemon to shut down before replacing binaries
    std::string resp;
    ipc::send_request(R"({"cmd":"quit"})", resp, 400);

    std::vector<std::string> args = {
        "--apply-update",
        os::path_to_utf8(payload_root),
        os::path_to_utf8(install_dir),
        std::to_string(current_pid())
    };
    if (!os::spawn_detached(helper_exe, args)) {
        out_error = "Failed to launch update helper process";
        return false;
    }
    return true;
}

int run_apply_update(const std::filesystem::path& payload_root,
                     const std::filesystem::path& install_dir,
                     uint32_t caller_pid) {
    wait_for_pid_exit(caller_pid, 10000);

    // Ensure daemon is completely gone as well
    for (int i = 0; i < 40; ++i) {
        std::string resp;
        if (!ipc::send_request(R"({"cmd":"get_state"})", resp, 150)) {
            break;
        }
        if (i == 0) {
            std::string qresp;
            ipc::send_request(R"({"cmd":"quit"})", qresp, 250);
        }
        os::sleep_ms(150);
    }
    os::sleep_ms(150);

    std::string err;
    if (!copy_staged_update_files(payload_root, install_dir, err)) {
        return 1;
    }

#ifdef _WIN32
    os::spawn_detached(install_dir / "OSMV.exe", {"--gui"});
#else
    os::spawn_detached(install_dir / "osmv-gui", {});
#endif
    return 0;
}

void cleanup_temp_update_files(const std::filesystem::path& install_dir) {
    std::error_code ec;
    std::filesystem::path stage_dir = os::temp_dir() / "osmv_update";
    if (std::filesystem::exists(stage_dir, ec)) {
        std::filesystem::remove_all(stage_dir, ec);
    }
#ifdef _WIN32
    std::filesystem::path old_exe = install_dir / "OSMV.exe.old";
    if (std::filesystem::exists(old_exe, ec)) {
        std::filesystem::remove(old_exe, ec);
    }
#else
    (void)install_dir;
#endif
}

UpdateManager::~UpdateManager() {
    cancel();
    join_worker();
}

void UpdateManager::join_worker() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

void UpdateManager::cancel() {
    cancel_requested_.store(true);
}

void UpdateManager::set_error(const std::string& error_msg) {
    std::lock_guard<std::mutex> lock(mutex_);
    snap_.phase = UpdatePhase::Error;
    snap_.error = error_msg;
}

UpdateSnapshot UpdateManager::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return snap_;
}

void UpdateManager::check_async(bool user_initiated) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (snap_.phase == UpdatePhase::Checking ||
            snap_.phase == UpdatePhase::Downloading ||
            snap_.phase == UpdatePhase::Verifying ||
            snap_.phase == UpdatePhase::Extracting ||
            snap_.phase == UpdatePhase::ReadyToApply) {
            return;
        }
    }
    join_worker();
    cancel_requested_.store(false);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.phase = UpdatePhase::Checking;
        snap_.user_initiated = user_initiated;
        snap_.downloaded_bytes = 0;
        snap_.total_bytes = 0;
        snap_.error.clear();
    }

    worker_ = std::thread([this, user_initiated]() {
        http::HttpResponse res = http::get(kGithubLatestReleaseApi, github_api_headers(), 8000);
        if (cancel_requested_.load()) return;

        if (!res.ok) {
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.phase = UpdatePhase::Error;
            snap_.error = res.error.empty() ? "GitHub API request failed" : res.error;
            return;
        }

        ReleaseInfo info;
        std::string parse_err;
        if (!parse_github_release_json(res.body, current_platform_asset_suffix(), info, parse_err)) {
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.phase = UpdatePhase::Error;
            snap_.error = parse_err;
            return;
        }

        const bool newer = is_newer_version(info.version, current_version());
        const bool writable = is_install_dir_writable(os::exe_dir());

        std::lock_guard<std::mutex> lock(mutex_);
        snap_.release = std::move(info);
        snap_.install_writable = writable;
        snap_.user_initiated = user_initiated;
        snap_.phase = newer ? UpdatePhase::UpdateAvailable : UpdatePhase::UpToDate;
    });
}

void UpdateManager::start_install_async() {
    ReleaseInfo rel;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (snap_.phase != UpdatePhase::UpdateAvailable && snap_.phase != UpdatePhase::Error) {
            return;
        }
        if (snap_.release.asset_url.empty()) {
            snap_.phase = UpdatePhase::Error;
            snap_.error = "No release asset URL available";
            return;
        }
        rel = snap_.release;
    }

    join_worker();
    cancel_requested_.store(false);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        snap_.phase = UpdatePhase::Downloading;
        snap_.downloaded_bytes = 0;
        snap_.total_bytes = rel.asset_size;
        snap_.error.clear();
        snap_.staged_payload_root.clear();
        snap_.staged_install_dir.clear();
    }

    worker_ = std::thread([this, rel]() {
        std::filesystem::path stage_dir = os::temp_dir() / "osmv_update";
        std::error_code ec;
        std::filesystem::remove_all(stage_dir, ec);
        std::filesystem::create_directories(stage_dir, ec);

        std::filesystem::path archive_path = stage_dir / rel.asset_name;
        std::filesystem::path extract_dir = stage_dir / "extracted";

        auto dl_res = http::download_file(
            rel.asset_url,
            archive_path,
            {{"Accept", "application/octet-stream"}},
            180000,
            [this, fallback_total = rel.asset_size](uint64_t done, uint64_t total) -> bool {
                std::lock_guard<std::mutex> lock(mutex_);
                snap_.downloaded_bytes = done;
                if (total > 0) snap_.total_bytes = total;
                else if (fallback_total > 0) snap_.total_bytes = fallback_total;
                return !cancel_requested_.load();
            });

        if (cancel_requested_.load()) {
            std::filesystem::remove_all(stage_dir, ec);
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.phase = UpdatePhase::UpdateAvailable;
            snap_.downloaded_bytes = 0;
            return;
        }

        if (!dl_res.ok) {
            std::filesystem::remove_all(stage_dir, ec);
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.phase = UpdatePhase::Error;
            snap_.error = dl_res.error.empty() ? "Download failed" : dl_res.error;
            return;
        }

        // Verify SHA-256 against SHA256SUMS.txt if provided by release
        if (!rel.sha256sums_url.empty()) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                snap_.phase = UpdatePhase::Verifying;
            }
            http::HttpResponse sums_res = http::get(rel.sha256sums_url, {}, 15000);
            if (!sums_res.ok) {
                std::filesystem::remove_all(stage_dir, ec);
                std::lock_guard<std::mutex> lock(mutex_);
                snap_.phase = UpdatePhase::Error;
                snap_.error = "Failed to download SHA256SUMS.txt: " + sums_res.error;
                return;
            }
            std::string expected = find_expected_sha256(sums_res.body, rel.asset_name);
            if (expected.empty()) {
                std::filesystem::remove_all(stage_dir, ec);
                std::lock_guard<std::mutex> lock(mutex_);
                snap_.phase = UpdatePhase::Error;
                snap_.error = "Archive checksum missing from SHA256SUMS.txt";
                return;
            }
            std::string actual = sha256_file(archive_path);
            if (actual.empty() || actual != expected) {
                std::filesystem::remove_all(stage_dir, ec);
                std::lock_guard<std::mutex> lock(mutex_);
                snap_.phase = UpdatePhase::Error;
                snap_.error = "SHA-256 verification failed";
                return;
            }
        }

        if (cancel_requested_.load()) {
            std::filesystem::remove_all(stage_dir, ec);
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.phase = UpdatePhase::UpdateAvailable;
            snap_.downloaded_bytes = 0;
            return;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.phase = UpdatePhase::Extracting;
        }

        std::string extract_err;
        if (!extract_release_archive(archive_path, extract_dir, extract_err)) {
            std::filesystem::remove_all(stage_dir, ec);
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.phase = UpdatePhase::Error;
            snap_.error = extract_err;
            return;
        }

        std::filesystem::path payload_root = locate_extracted_root(extract_dir);
#ifdef _WIN32
        std::filesystem::path expected_bin = payload_root / "OSMV.exe";
#else
        std::filesystem::path expected_bin = payload_root / "osmv";
#endif
        if (!std::filesystem::exists(expected_bin, ec)) {
            std::filesystem::remove_all(stage_dir, ec);
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.phase = UpdatePhase::Error;
            snap_.error = "Extracted archive does not contain OSMV executable";
            return;
        }

        std::filesystem::path install_dir = os::exe_dir();
        if (!is_install_dir_writable(install_dir)) {
            std::filesystem::remove_all(stage_dir, ec);
            std::lock_guard<std::mutex> lock(mutex_);
            snap_.install_writable = false;
            snap_.phase = UpdatePhase::Error;
            snap_.error = "Installation directory is read-only";
            return;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        snap_.staged_payload_root = payload_root;
        snap_.staged_install_dir = install_dir;
        snap_.install_writable = true;
        snap_.phase = UpdatePhase::ReadyToApply;
    });
}

} // namespace osmv::updater
