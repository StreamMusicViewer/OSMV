#include "common/formatter.hpp"
#include "common/obs_widget.hpp"
#include "common/settings.hpp"
#include "common/types.hpp"
#include "common/updater.hpp"
#include "common/version.hpp"

#include <cassert>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace osmv;

#define CHECK(cond)                                                                         \
    do {                                                                                    \
        if (!(cond)) {                                                                      \
            std::cerr << "FAIL at line " << __LINE__ << ": " << #cond << "\n";              \
            return 1;                                                                       \
        }                                                                                   \
    } while (0)

int main() {
    // 1. Time formatter
    {
        std::tm tm_pm{};
        tm_pm.tm_hour = 16;
        tm_pm.tm_min = 5;
        tm_pm.tm_sec = 9;
        auto [pc24, out24] = fmt::format_time_string("$h:$m:$s", false, &tm_pm);
        CHECK(pc24 == "16:05:09");
        CHECK(out24 == "16:05:09");

        auto [pc12, out12] = fmt::format_time_string("$h:$m:$s $tt", true, &tm_pm);
        CHECK(pc12 == "04:05:09 PM");
        CHECK(out12 == "04:05:09 PM");

        std::tm tm_mid{};
        tm_mid.tm_hour = 0;
        tm_mid.tm_min = 0;
        tm_mid.tm_sec = 1;
        auto [pc0, out0] = fmt::format_time_string("$h:$m $tt", true, &tm_mid);
        CHECK(pc0 == "12:00:01 AM");
        CHECK(out0 == "12:00 AM");
    }

    // 2. Date formatter (FR & EN)
    {
        std::tm tm_d{};
        tm_d.tm_year = 2013 - 1900;
        tm_d.tm_mon = 5; // June
        tm_d.tm_mday = 25;
        tm_d.tm_wday = 2; // Tuesday

        CHECK(fmt::format_date_string("$dd-MM-yy", "$date", "en", &tm_d) == "25-06-13");
        CHECK(fmt::format_date_string("$dd-MM-yyyy", "$date", "en", &tm_d) == "25-06-2013");
        CHECK(fmt::format_date_string("$dd MMMM yyyy", "Today: $date", "en", &tm_d) == "Today: 25 June 2013");
        CHECK(fmt::format_date_string("$dddd dd MMMM yyyy", "$date", "en", &tm_d) == "Tuesday 25 June 2013");
        CHECK(fmt::format_date_string("$dddd dd MMMM yyyy", "$date", "fr", &tm_d) == "mardi 25 juin 2013");
    }

    // 3. Countdown, Chrono Down, Chrono Up
    {
        std::tm target{};
        target.tm_year = 2026 - 1900;
        target.tm_mon = 0;
        target.tm_mday = 2;
        target.tm_hour = 12;
        target.tm_min = 0;
        target.tm_sec = 0;
        target.tm_isdst = -1;
        std::time_t target_t = std::mktime(&target);

        auto cd = fmt::format_countdown_string(2026, 1, 2, 12, 0, 0, "$d d $h:$m:$s", "Done!", true, target_t - 90061);
        CHECK(!cd.reached);
        CHECK(cd.remaining_seconds == 90061);
        CHECK(cd.output == "1 d 01:01:01");

        auto cd_done = fmt::format_countdown_string(2026, 1, 2, 12, 0, 0, "$h:$m:$s", "Live!", true, target_t + 10);
        CHECK(cd_done.reached);
        CHECK(cd_done.output == "Live!");

        CHECK(fmt::format_chrono_down(0, "$h:$m:$s", "Break over", true) == "Break over");
        CHECK(fmt::format_chrono_down(65100, "$h:$m:$s", "Break over", true) == "00:01:06");

        // Test exact 1-second boundary behavior for Chrono Down
        CHECK(fmt::format_chrono_down(10000, "$s", "0", false) == "10");
        CHECK(fmt::format_chrono_down(9001, "$s", "0", false) == "10");
        CHECK(fmt::format_chrono_down(9000, "$s", "0", false) == "9");
        CHECK(fmt::format_chrono_down(8999, "$s", "0", false) == "9");
        CHECK(fmt::format_chrono_down(1001, "$s", "0", false) == "2");
        CHECK(fmt::format_chrono_down(1000, "$s", "0", false) == "1");
        CHECK(fmt::format_chrono_down(1, "$s", "0", false) == "1");
        CHECK(fmt::format_chrono_down(0, "$s", "Done!", false) == "Done!");
        CHECK(fmt::format_chrono_down(-100, "$s", "Done!", false) == "Done!");

        // 1h 15m 35s = 4535s
        CHECK(fmt::format_chrono_up(4535000, "$totalminutes:$s", true) == "75:35");
        CHECK(fmt::format_chrono_up(4535000, "$h:$m:$s", false) == "1:15:35");
        CHECK(fmt::format_chrono_up((2 * 86400 + 3 * 3600 + 4 * 60 + 5) * 1000LL, "$d days $h:$m:$s", true) == "2 days 03:04:05");
    }

    // 4. Now Playing formatter + UTF-8 upper
    {
        std::string s = fmt::format_now_playing("Été", "Café", "Rêve", "$artist_upper - '$song' ($album_upper)");
        CHECK(s == "CAFÉ - 'Été' (RÊVE)");
    }

    // 5. System Info formatter
    {
        SystemMetrics m;
        m.cpu_percent = 12.4;
        m.ram_avail_mb = 8192;
        m.ram_in_use_percent = 48.2;
        m.ram_avail_percent = 51.8;
        m.process_count = 195;
        m.upload_bytes_per_sec = 1600.0;   // 12.8 Kbps
        m.download_bytes_per_sec = 250000.0; // 2.0 Mbps

        std::string out = fmt::format_system_info(
            m, "$CPU_USAGE | $RAM_MB_AVAIL | $RAM_%_IN_USE | $RAM_%_AVAIL | $AMOUNT_PROCESSES | $UPLOAD | $DOWNLOAD");
        CHECK(out == "12 % | 8192 MB | 48 % | 52 % | 195 | 12.8 Kbps | 2.0 Mbps");
    }

    // 6. Twitch viewers & token extraction
    {
        CHECK(fmt::format_twitch_viewers(1423, true, "Viewers: $viewers", "Offline") == "Viewers: 1423");
        CHECK(fmt::format_twitch_viewers(1423, false, "Viewers: $viewers", "Hors ligne") == "Hors ligne");
        CHECK(fmt::extract_twitch_token("http://localhost/#access_token=abc123xyz&scope=channel%3Amanage%3Abroadcast&token_type=bearer") == "abc123xyz");
        CHECK(fmt::extract_twitch_token("  oauth:tok999  ") == "tok999");
        CHECK(fmt::extract_twitch_token("rawtoken42") == "rawtoken42");
    }

    // 7. Base64 & URL encoding
    {
        std::string orig = "Hello OSMV v3! \xC3\xA9";
        std::string b64 = fmt::base64_encode(reinterpret_cast<const uint8_t*>(orig.data()), orig.size());
        auto dec = fmt::base64_decode(b64);
        CHECK(std::string(dec.begin(), dec.end()) == orig);
        CHECK(fmt::url_decode("file%20name%2Btest.png") == "file name+test.png");
    }

    // 8. Backward-compatible settings load & roundtrip
    {
        const char* v2_json = R"({
            "nowPlayingEnabled": false,
            "dynamicColor": true,
            "audioVisualizer": true,
            "discord": {
                "enabled": true,
                "client_id": "999888777",
                "status_key_playing": "play_custom"
            },
            "time": {
                "enabled": true,
                "format": "$h:$m",
                "use_ampm": true
            }
        })";
        AppSettings s;
        CHECK(cfg::settings_from_json_string(v2_json, s));
        CHECK(!s.now_playing_enabled);
        CHECK(s.dynamic_color);
        CHECK(s.audio_visualizer);
        CHECK(s.discord.enabled);
        CHECK(s.discord.client_id == "999888777");
        CHECK(s.discord.status_key_playing == "play_custom");
        CHECK(s.time.enabled);
        CHECK(s.time.format == "$h:$m");
        CHECK(s.time.use_ampm);

        s.textline.filename = "../../bad/path.txt";
        s.dynamic_files.rules.push_back(DynamicFileRule{true, "../img.png", "https://example.com", "image", 30, ""});
        std::string serialized = cfg::settings_to_json_string(s, false);
        AppSettings s2;
        CHECK(cfg::settings_from_json_string(serialized, s2));
        CHECK(s2.textline.filename.find("..") != 0 || s2.textline.filename.find('/') == std::string::npos);
        CHECK(s2.dynamic_files.rules.size() == 1);
        CHECK(s2.dynamic_files.rules[0].filename.find('/') == std::string::npos);
    }

    // 9. CachedTextWriter
    {
        auto tmp = std::filesystem::temp_directory_path() / "osmv_test_writer.txt";
        auto missing = std::filesystem::temp_directory_path() / "osmv_test_missing.txt";
        std::error_code ec;
        std::filesystem::remove(tmp, ec);
        std::filesystem::remove(missing, ec);
        cfg::CachedTextWriter w;
        w.write_if_changed(tmp, "hello");
        CHECK(std::filesystem::exists(tmp));
        w.write_if_changed(tmp, "hello");
        w.clear_if_exists(tmp);
        CHECK(std::filesystem::exists(tmp));
        CHECK(std::filesystem::file_size(tmp) == 0);
        w.clear_if_exists(tmp);
        CHECK(std::filesystem::exists(tmp));
        CHECK(std::filesystem::file_size(tmp) == 0);
        w.clear_if_exists(missing);
        CHECK(!std::filesystem::exists(missing));
        w.remove_if_exists(tmp);
        CHECK(!std::filesystem::exists(tmp));
    }

    // 10. OBS Overlay Studio presets, tokens, colors, CSS generation, and settings roundtrip
    {
        CHECK(obs::preset_catalog().size() >= 7);
        AppSettings s;
        CHECK(obs::apply_preset(s.obs_widget, "vinyl"));
        CHECK(s.obs_widget.preset == "vinyl");
        CHECK(s.obs_widget.spin_artwork);
        CHECK(s.obs_widget.viz_style == "mirrored");

        uint8_t r = 0, g = 0, b = 0, a = 0;
        CHECK(obs::parse_hex_rgba("#7C5CFF80", r, g, b, a));
        CHECK(r == 0x7C && g == 0x5C && b == 0xFF && a == 0x80);
        CHECK(obs::format_hex_rgba(r, g, b, a) == "#7C5CFF80");

        std::string txt = obs::format_widget_text("$song_upper | $player ($status_upper)", "Midnight City", "M83", "Album", "Spotify", "playing");
        CHECK(txt == "MIDNIGHT CITY | Spotify (PLAYING)");

        s.obs_widget.custom_css_enabled = true;
        s.obs_widget.custom_css = ".widget-container { opacity: 0.95; }";
        std::string css = obs::generate_studio_css(s);
        CHECK(css.find(".obs-stack") != std::string::npos);
        CHECK(css.find(".widget-container") != std::string::npos);

        std::string json_out = cfg::settings_to_json_string(s, false);
        AppSettings loaded;
        CHECK(cfg::settings_from_json_string(json_out, loaded));
        CHECK(loaded.obs_widget.preset == "vinyl");
        CHECK(loaded.obs_widget.spin_artwork);
        CHECK(loaded.obs_widget.custom_css_enabled);
        CHECK(loaded.obs_widget.custom_css == ".widget-container { opacity: 0.95; }");

        // Multi-scene custom presets & reset to defaults
        s.dynamic_color = true;
        s.audio_visualizer = true;
        CHECK(obs::upsert_custom_preset(s, "GamingScene"));
        CHECK(s.obs_custom_presets.size() == 1);
        obs::reset_widget_defaults(s);
        CHECK(s.obs_widget.preset == "classic");
        CHECK(!s.dynamic_color);
        CHECK(!s.audio_visualizer);
        CHECK(s.obs_custom_presets.size() == 1);
        CHECK(obs::apply_custom_preset(s, "GamingScene"));
        CHECK(s.obs_widget.preset == "user:GamingScene");
        CHECK(s.dynamic_color);
        CHECK(s.audio_visualizer);

        std::string json_with_presets = cfg::settings_to_json_string(s, false);
        AppSettings loaded_presets;
        CHECK(cfg::settings_from_json_string(json_with_presets, loaded_presets));
        CHECK(loaded_presets.obs_custom_presets.size() == 1);
        CHECK(loaded_presets.obs_custom_presets[0].name == "GamingScene");
        CHECK(obs::delete_custom_preset(loaded_presets, "GamingScene"));
        CHECK(loaded_presets.obs_custom_presets.empty());

        // Script-tag safe JSON assignment for file:/// OBS sources
        std::string js_song = cfg::json_script_assignment("__OSMV_CURRENT_SONG", "{\"title\":\"a</script>b\"}");
        CHECK(js_song == "window.__OSMV_CURRENT_SONG = {\"title\":\"a<\\/script>b\"};\n");
        std::string js_null = cfg::json_script_assignment("__OSMV_CURRENT_SONG", "null");
        CHECK(js_null == "window.__OSMV_CURRENT_SONG = null;\n");
    }

    // 11. Build version metadata
    {
        CHECK(OSMV_VERSION_MAJOR >= 5);
        std::string ver(OSMV_VERSION_STR);
        CHECK(!ver.empty());
        CHECK(ver.find('.') != std::string::npos);
    }

    // 12. Auto-updater: SemVer, SHA-256, GitHub release JSON, safe payload copy & settings roundtrip
    {
        auto v1 = updater::parse_semver("v5.2.0");
        auto v2 = updater::parse_semver("5.1.9");
        auto vpre = updater::parse_semver("v5.2.0-beta.1");
        CHECK(v1.valid && v1.major == 5 && v1.minor == 2 && v1.patch == 0 && v1.prerelease.empty());
        CHECK(v2.valid && v2.major == 5 && v2.minor == 1 && v2.patch == 9);
        CHECK(vpre.valid && vpre.prerelease == "beta.1");
        CHECK(!updater::parse_semver("invalid-tag").valid);

        CHECK(updater::is_newer_version(v1, v2));
        CHECK(!updater::is_newer_version(v2, v1));
        CHECK(!updater::is_newer_version(v1, v1));
        CHECK(!updater::is_newer_version(vpre, v2)); // ignore prerelease when current is stable
        CHECK(updater::is_newer_version(v1, vpre));  // stable 5.2.0 is newer than 5.2.0-beta.1

        // FIPS 180-4 SHA-256 standard vector: "abc"
        const char* abc = "abc";
        CHECK(updater::sha256_bytes(reinterpret_cast<const uint8_t*>(abc), 3) ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

        auto tmp_hash_file = std::filesystem::temp_directory_path() / "osmv_test_sha256.bin";
        {
            std::ofstream hf(tmp_hash_file, std::ios::binary | std::ios::trunc);
            hf.write("abc", 3);
        }
        CHECK(updater::sha256_file(tmp_hash_file) ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        std::error_code ec;
        std::filesystem::remove(tmp_hash_file, ec);

        std::string sums =
            "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA  OSMV_v5.2.0_linux.tar.gz\n"
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad *OSMV_v5.2.0_win.zip\n";
        CHECK(updater::find_expected_sha256(sums, "OSMV_v5.2.0_win.zip") ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        CHECK(updater::find_expected_sha256(sums, "OSMV_v5.2.0_linux.tar.gz") ==
              "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
        CHECK(updater::find_expected_sha256(sums, "missing.zip").empty());

        const char* gh_json = R"({
            "tag_name": "v5.2.0",
            "name": "OSMV v5.2.0",
            "draft": false,
            "prerelease": false,
            "html_url": "https://github.com/StreamMusicViewer/OSMV/releases/tag/v5.2.0",
            "body": "Bug fixes and improvements",
            "assets": [
                {"name": "OSMV_v5.2.0_win.zip", "browser_download_url": "https://example.com/win.zip", "size": 12345},
                {"name": "OSMV_v5.2.0_linux.tar.gz", "browser_download_url": "https://example.com/linux.tar.gz", "size": 23456},
                {"name": "OSMV_v5.2.0_macos.tar.gz", "browser_download_url": "https://example.com/macos.tar.gz", "size": 34567},
                {"name": "SHA256SUMS.txt", "browser_download_url": "https://example.com/SHA256SUMS.txt", "size": 300}
            ]
        })";
        updater::ReleaseInfo rel;
        std::string perr;
        CHECK(updater::parse_github_release_json(gh_json, "_win.zip", rel, perr));
        CHECK(rel.tag_name == "v5.2.0");
        CHECK(rel.asset_name == "OSMV_v5.2.0_win.zip");
        CHECK(rel.asset_url == "https://example.com/win.zip");
        CHECK(rel.sha256sums_url == "https://example.com/SHA256SUMS.txt");

        const char* draft_json = R"({"tag_name":"v5.2.0","draft":true,"prerelease":false,"assets":[]})";
        CHECK(!updater::parse_github_release_json(draft_json, "_win.zip", rel, perr));

        // Safe payload copy preserves user settings & dynamic_text
        auto test_root = std::filesystem::temp_directory_path() / "osmv_update_copy_test";
        std::filesystem::remove_all(test_root, ec);
        auto payload_dir = test_root / "payload";
        auto install_dir = test_root / "install";
        std::filesystem::create_directories(payload_dir / "shared", ec);
        std::filesystem::create_directories(install_dir / "shared" / "dynamic_text", ec);

        auto write_str = [](const std::filesystem::path& p, const std::string& data) {
            std::ofstream f(p, std::ios::binary | std::ios::trunc);
            f.write(data.data(), static_cast<std::streamsize>(data.size()));
        };
        auto read_str = [](const std::filesystem::path& p) {
            std::ifstream f(p, std::ios::binary);
            return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        };

#ifdef _WIN32
        write_str(payload_dir / "OSMV.exe", "NEW_BIN");
        write_str(install_dir / "OSMV.exe", "OLD_BIN");
#else
        write_str(payload_dir / "osmv", "NEW_DAEMON");
        write_str(payload_dir / "osmv-gui", "NEW_GUI");
        write_str(install_dir / "osmv", "OLD_DAEMON");
        write_str(install_dir / "osmv-gui", "OLD_GUI");
#endif
        write_str(payload_dir / "shared" / "index.html", "<html>new</html>");
        write_str(install_dir / "shared" / "index.html", "<html>old</html>");
        write_str(install_dir / "shared" / "settings.json", "{\"user\":true}");
        write_str(install_dir / "shared" / "widget_config.json", "{\"custom\":1}");
        write_str(install_dir / "shared" / "dynamic_text" / "PlayingNow.txt", "KeepMe");

        std::string cerr;
        CHECK(updater::copy_staged_update_files(payload_dir, install_dir, cerr));
#ifdef _WIN32
        CHECK(read_str(install_dir / "OSMV.exe") == "NEW_BIN");
#else
        CHECK(read_str(install_dir / "osmv") == "NEW_DAEMON");
        CHECK(read_str(install_dir / "osmv-gui") == "NEW_GUI");
#endif
        CHECK(read_str(install_dir / "shared" / "index.html") == "<html>new</html>");
        CHECK(read_str(install_dir / "shared" / "settings.json") == "{\"user\":true}");
        CHECK(read_str(install_dir / "shared" / "widget_config.json") == "{\"custom\":1}");
        CHECK(read_str(install_dir / "shared" / "dynamic_text" / "PlayingNow.txt") == "KeepMe");
        std::filesystem::remove_all(test_root, ec);

        // GeneralSettings auto-update fields roundtrip
        AppSettings us;
        us.general.auto_check_updates = false;
        us.general.last_update_check_epoch = 1796770000LL;
        AppSettings us2;
        CHECK(cfg::settings_from_json_string(cfg::settings_to_json_string(us, false), us2));
        CHECK(!us2.general.auto_check_updates);
        CHECK(us2.general.last_update_check_epoch == 1796770000LL);
    }

    std::cout << "All OSMV C++ unit tests passed!\n";
    return 0;
}

