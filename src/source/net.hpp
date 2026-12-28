#pragma once
// SwitchUpdater.ovl 1.6.0: HTTPS transport for the kit installer. Bodies go straight to disk.
#include "sdio.hpp"
#include <atomic>
#include <curl/curl.h>

namespace net {

struct Ctx {
    std::atomic<bool> cancel{false};
    std::atomic<int> percent{-1};
    std::string lastError;
};

struct Sink { FILE* f; long long written; long long cap; };

inline size_t onData(char* p, size_t s, size_t n, void* u) {
    Sink* k = static_cast<Sink*>(u);
    size_t len = s * n;
    k->written += static_cast<long long>(len);
    if (k->written > k->cap) return 0;
    return std::fwrite(p, 1, len, k->f);
}
inline size_t discard(char*, size_t s, size_t n, void*) { return s * n; }
inline int onProgress(void* u, curl_off_t total, curl_off_t now, curl_off_t, curl_off_t) {
    Ctx* c = static_cast<Ctx*>(u);
    if (total > 0) c->percent.store(static_cast<int>(now * 100 / total));
    return c->cancel.load() ? 1 : 0;
}

inline CURL* make(Ctx& c, const std::string& url) {
    CURL* h = curl_easy_init();
    if (!h) return nullptr;
    curl_easy_setopt(h, CURLOPT_URL, url.c_str());
    curl_easy_setopt(h, CURLOPT_USERAGENT, "SwitchUpdater-ovl/1.6.0");
    curl_easy_setopt(h, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(h, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
    curl_easy_setopt(h, CURLOPT_SSLVERSION, CURL_SSLVERSION_TLSv1_2);
    curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(h, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(h, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
    curl_easy_setopt(h, CURLOPT_REDIR_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
    curl_easy_setopt(h, CURLOPT_BUFFERSIZE, 16L * 1024);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_LIMIT, 64L);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(h, CURLOPT_TIMEOUT, 300L);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(h, CURLOPT_XFERINFOFUNCTION, onProgress);
    curl_easy_setopt(h, CURLOPT_XFERINFODATA, &c);
    return h;
}

inline std::string urlDecode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) { o += static_cast<char>(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; }
        else o += s[i];
    }
    return o;
}

// Same approach as the desktop app: read the redirect of /releases/latest (no API rate limit).
inline std::string latestTag(Ctx& c, const std::string& repo) {
    c.percent.store(-1);
    CURL* h = make(c, "https://github.com/" + repo + "/releases/latest");
    if (!h) return "";
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(h, CURLOPT_NOBODY, 1L);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, discard);
    CURLcode rc = curl_easy_perform(h);
    std::string tag;
    if (rc == CURLE_OK) {
        char* loc = nullptr;
        curl_easy_getinfo(h, CURLINFO_REDIRECT_URL, &loc);
        if (loc) {
            std::string l = loc;
            size_t i = l.find("/releases/tag/");
            if (i != std::string::npos) tag = urlDecode(l.substr(i + 14));
        }
    } else c.lastError = curl_easy_strerror(rc);
    curl_easy_cleanup(h);
    return tag;
}

inline bool download(Ctx& c, const std::string& url, const std::string& dst) {
    c.percent.store(0);
    if (!sdio::mkdirs(sdio::dirOf(dst))) return false;
    FILE* f = std::fopen(sdio::abs(dst).c_str(), "wb");
    if (!f) return false;
    std::vector<char> fbuf(16 * 1024);
    std::setvbuf(f, fbuf.data(), _IOFBF, fbuf.size());
    Sink k{f, 0, 48LL * 1024 * 1024};
    CURL* h = make(c, url);
    bool ok = false;
    if (h) {
        curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(h, CURLOPT_MAXREDIRS, 6L);
        curl_easy_setopt(h, CURLOPT_FAILONERROR, 1L);
        curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, onData);
        curl_easy_setopt(h, CURLOPT_WRITEDATA, &k);
        CURLcode rc = curl_easy_perform(h);
        long code = 0;
        curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &code);
        ok = rc == CURLE_OK && code == 200 && k.written > 0;
        if (!ok) c.lastError = rc != CURLE_OK ? curl_easy_strerror(rc) : ("HTTP " + std::to_string(code));
        curl_easy_cleanup(h);
    }
    if (std::fclose(f) != 0) ok = false;
    if (!ok) sdio::removeFile(dst);
    c.percent.store(-1);
    return ok;
}

} // namespace net
