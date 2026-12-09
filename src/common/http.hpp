#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace osmv::http {

struct HttpResponse {
    bool ok = false;
    int status_code = 0;
    std::string content_type;
    std::string body;
    std::string error;
};

using ProgressCallback = std::function<bool(uint64_t downloaded_bytes, uint64_t total_bytes)>;

struct DownloadResult {
    bool ok = false;
    int status_code = 0;
    uint64_t bytes_written = 0;
    std::string error;
};

HttpResponse request(const std::string& method,
                     const std::string& url,
                     const std::vector<std::pair<std::string, std::string>>& headers = {},
                     const std::string& body = "",
                     int timeout_ms = 6000);

inline HttpResponse get(const std::string& url,
                        const std::vector<std::pair<std::string, std::string>>& headers = {},
                        int timeout_ms = 6000) {
    return request("GET", url, headers, "", timeout_ms);
}

DownloadResult download_file(const std::string& url,
                             const std::filesystem::path& dest_path,
                             const std::vector<std::pair<std::string, std::string>>& headers = {},
                             int timeout_ms = 120000,
                             ProgressCallback on_progress = nullptr);

std::vector<std::pair<std::string, std::string>> parse_header_lines(const std::string& raw);

} // namespace osmv::http

