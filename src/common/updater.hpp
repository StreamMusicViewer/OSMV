#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

namespace osmv::updater {

inline constexpr const char* kGithubLatestReleaseApi =
    "https://api.github.com/repos/StreamMusicViewer/OSMV/releases/latest";
inline constexpr const char* kGithubReleasesPage =
    "https://github.com/StreamMusicViewer/OSMV/releases";

struct SemVer {
    int major = 0;
    int minor = 0;
    int patch = 0;
    std::string prerelease;
    bool valid = false;
};

SemVer parse_semver(const std::string& tag);
SemVer current_version();
bool is_newer_version(const SemVer& candidate, const SemVer& current);
std::string current_platform_asset_suffix();

struct ReleaseInfo {
    std::string tag_name;
    SemVer version;
    std::string release_name;
    std::string html_url;
    std::string release_notes;
    std::string published_at;
    std::string asset_name;
    std::string asset_url;
    uint64_t asset_size = 0;
    std::string sha256sums_url;
};

bool parse_github_release_json(const std::string& json_str,
                               const std::string& platform_suffix,
                               ReleaseInfo& out,
                               std::string& out_error);

std::string sha256_bytes(const uint8_t* data, size_t len);
std::string sha256_file(const std::filesystem::path& path);
std::string find_expected_sha256(const std::string& sums_text, const std::string& filename);

bool is_install_dir_writable(const std::filesystem::path& install_dir);
bool extract_release_archive(const std::filesystem::path& archive_path,
                             const std::filesystem::path& extract_dir,
                             std::string& out_error);
std::filesystem::path locate_extracted_root(const std::filesystem::path& extract_dir);
bool copy_staged_update_files(const std::filesystem::path& payload_root,
                              const std::filesystem::path& install_dir,
                              std::string& out_error);
bool launch_apply_update_helper(const std::filesystem::path& payload_root,
                                const std::filesystem::path& install_dir,
                                std::string& out_error);
int run_apply_update(const std::filesystem::path& payload_root,
                     const std::filesystem::path& install_dir,
                     uint32_t caller_pid);
void cleanup_temp_update_files(const std::filesystem::path& install_dir);

enum class UpdatePhase {
    Idle,
    Checking,
    UpToDate,
    UpdateAvailable,
    Downloading,
    Verifying,
    Extracting,
    ReadyToApply,
    Error
};

struct UpdateSnapshot {
    UpdatePhase phase = UpdatePhase::Idle;
    ReleaseInfo release;
    uint64_t downloaded_bytes = 0;
    uint64_t total_bytes = 0;
    bool install_writable = true;
    bool user_initiated = false;
    std::filesystem::path staged_payload_root;
    std::filesystem::path staged_install_dir;
    std::string error;
};

class UpdateManager {
public:
    UpdateManager() = default;
    ~UpdateManager();

    UpdateManager(const UpdateManager&) = delete;
    UpdateManager& operator=(const UpdateManager&) = delete;

    void check_async(bool user_initiated);
    void start_install_async();
    void cancel();
    void set_error(const std::string& error_msg);
    UpdateSnapshot snapshot() const;

private:
    void join_worker();

    mutable std::mutex mutex_;
    UpdateSnapshot snap_;
    std::atomic<bool> cancel_requested_{false};
    std::thread worker_;
};

} // namespace osmv::updater
