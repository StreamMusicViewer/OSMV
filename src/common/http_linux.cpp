#include "http.hpp"
#include "common/version.hpp"

#include <curl/curl.h>
#include <algorithm>
#include <fstream>

namespace osmv::http {

namespace {
constexpr size_t kMaxResponseBytes = 10 * 1024 * 1024;
constexpr uint64_t kMaxDownloadBytes = 128ULL * 1024 * 1024;

struct CurlGlobalInit {
    CurlGlobalInit() { curl_global_init(CURL_GLOBAL_DEFAULT); }
    ~CurlGlobalInit() { curl_global_cleanup(); }
};
CurlGlobalInit& ensure_curl_init() {
    static CurlGlobalInit inst;
    return inst;
}

size_t write_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* dst = static_cast<std::string*>(userdata);
    size_t n = size * nmemb;
    if (dst->size() + n > kMaxResponseBytes) return 0;
    dst->append(ptr, n);
    return n;
}

struct FileDownloadCtx {
    std::ofstream* out = nullptr;
    uint64_t bytes_written = 0;
    bool limit_exceeded = false;
    bool write_failed = false;
    bool canceled = false;
    ProgressCallback on_progress;
};

size_t file_write_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<FileDownloadCtx*>(userdata);
    size_t n = size * nmemb;
    if (ctx->bytes_written + n > kMaxDownloadBytes) {
        ctx->limit_exceeded = true;
        return 0;
    }
    ctx->out->write(ptr, static_cast<std::streamsize>(n));
    if (!(*ctx->out)) {
        ctx->write_failed = true;
        return 0;
    }
    ctx->bytes_written += n;
    return n;
}

int file_xfer_cb(void* clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
    auto* ctx = static_cast<FileDownloadCtx*>(clientp);
    if (!ctx->on_progress) return 0;
    uint64_t now_u = (dlnow > 0) ? static_cast<uint64_t>(dlnow) : 0;
    uint64_t tot_u = (dltotal > 0) ? static_cast<uint64_t>(dltotal) : 0;
    if (!ctx->on_progress(now_u, tot_u)) {
        ctx->canceled = true;
        return 1;
    }
    return 0;
}
} // namespace

HttpResponse request(const std::string& method,
                     const std::string& url,
                     const std::vector<std::pair<std::string, std::string>>& headers,
                     const std::string& body,
                     int timeout_ms) {
    ensure_curl_init();
    HttpResponse res;
    if (url.empty()) {
        res.error = "Empty URL";
        return res;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        res.error = "curl_easy_init failed";
        return res;
    }

    struct curl_slist* hdr_list = nullptr;
    for (const auto& [k, v] : headers) {
        std::string h = k + ": " + v;
        hdr_list = curl_slist_append(hdr_list, h.c_str());
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "OSMV/" OSMV_VERSION_STR);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(timeout_ms));
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(timeout_ms));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &res.body);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    if (hdr_list) {
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdr_list);
    }

    if (method != "GET") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
        if (!body.empty()) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
        }
    }

    CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        res.error = curl_easy_strerror(rc);
    } else {
        long code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        res.status_code = static_cast<int>(code);

        char* ct = nullptr;
        if (curl_easy_getinfo(curl, CURLINFO_CONTENT_TYPE, &ct) == CURLE_OK && ct) {
            res.content_type = ct;
        }
        res.ok = (res.status_code >= 200 && res.status_code < 300);
        if (!res.ok) {
            res.error = "HTTP " + std::to_string(res.status_code);
        }
    }

    if (hdr_list) curl_slist_free_all(hdr_list);
    curl_easy_cleanup(curl);
    return res;
}

DownloadResult download_file(const std::string& url,
                             const std::filesystem::path& dest_path,
                             const std::vector<std::pair<std::string, std::string>>& headers,
                             int timeout_ms,
                             ProgressCallback on_progress) {
    ensure_curl_init();
    DownloadResult res;
    if (url.empty()) {
        res.error = "Empty URL";
        return res;
    }

    std::error_code ec;
    if (dest_path.has_parent_path()) {
        std::filesystem::create_directories(dest_path.parent_path(), ec);
    }
    std::ofstream out(dest_path, std::ios::binary | std::ios::trunc);
    if (!out) {
        res.error = "Failed to open destination file";
        return res;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        out.close();
        std::filesystem::remove(dest_path, ec);
        res.error = "curl_easy_init failed";
        return res;
    }

    struct curl_slist* hdr_list = nullptr;
    for (const auto& [k, v] : headers) {
        std::string h = k + ": " + v;
        hdr_list = curl_slist_append(hdr_list, h.c_str());
    }

    FileDownloadCtx ctx;
    ctx.out = &out;
    ctx.on_progress = std::move(on_progress);

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "OSMV/" OSMV_VERSION_STR);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(timeout_ms));
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 15000L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, file_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, file_xfer_cb);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    if (hdr_list) {
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdr_list);
    }

    CURLcode rc = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    res.status_code = static_cast<int>(code);
    res.bytes_written = ctx.bytes_written;

    out.flush();
    bool stream_ok = static_cast<bool>(out);
    out.close();

    if (hdr_list) curl_slist_free_all(hdr_list);
    curl_easy_cleanup(curl);

    if (rc != CURLE_OK || !stream_ok) {
        std::filesystem::remove(dest_path, ec);
        if (ctx.canceled) res.error = "Download canceled";
        else if (ctx.limit_exceeded) res.error = "Download exceeds 128 MB safety limit";
        else if (ctx.write_failed || !stream_ok) res.error = "Disk write failed";
        else if (res.status_code >= 400) res.error = "HTTP " + std::to_string(res.status_code);
        else res.error = curl_easy_strerror(rc);
        return res;
    }

    res.ok = (res.status_code >= 200 && res.status_code < 300);
    if (!res.ok) {
        std::filesystem::remove(dest_path, ec);
        res.error = "HTTP " + std::to_string(res.status_code);
    }
    return res;
}

} // namespace osmv::http
