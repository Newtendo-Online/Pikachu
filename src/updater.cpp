#include "updater.hpp"
#include "config.hpp"

#include <curl/curl.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>
#include <algorithm>

using json = nlohmann::json;

static std::vector<int> parseVersion(std::string v) {
    if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.erase(0, 1);
    std::vector<int> out;
    std::stringstream ss(v);
    std::string part;
    while (std::getline(ss, part, '.')) out.push_back(atoi(part.c_str()));
    return out;
}

bool isNewer(const std::string& remote, const std::string& local) {
    auto a = parseVersion(remote);
    auto b = parseVersion(local);
    size_t n = std::max(a.size(), b.size());
    for (size_t i = 0; i < n; i++) {
        int x = i < a.size() ? a[i] : 0;
        int y = i < b.size() ? b[i] : 0;
        if (x > y) return true;
        if (x < y) return false;
    }
    return false;
}

static size_t writeToString(char* p, size_t s, size_t n, void* ud) {
    static_cast<std::string*>(ud)->append(p, s * n);
    return s * n;
}

static size_t writeToFile(char* p, size_t s, size_t n, void* ud) {
    return fwrite(p, s, n, static_cast<FILE*>(ud));
}

struct DlCtx {
    const ProgressCb* cb;
    uint64_t          fallbackTotal;
};

static int xferInfo(void* ud, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
    auto* c = static_cast<DlCtx*>(ud);
    double total = dltotal > 0 ? (double)dltotal : (double)c->fallbackTotal;
    if (c->cb && *c->cb) (*c->cb)((double)dlnow, total);
    return 0;
}

static void commonOpts(CURL* c) {
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Pikachu-Updater/" APP_VERSION);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 8L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
}

UpdateInfo checkForUpdate() {
    UpdateInfo info;

    CURL* c = curl_easy_init();
    if (!c) { info.error = "curl init"; return info; }

    std::string url  = std::string("https://api.github.com/repos/") + GH_OWNER + "/" + GH_REPO + "/releases/latest";
    std::string body;

    curl_slist* headers = curl_slist_append(nullptr, "Accept: application/vnd.github+json");
    commonOpts(c);
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeToString);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &body);

    CURLcode rc   = curl_easy_perform(c);
    long     code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(headers);
    curl_easy_cleanup(c);

    if (rc != CURLE_OK) { info.error = curl_easy_strerror(rc); return info; }
    if (code != 200)    { info.error = "HTTP " + std::to_string(code); return info; }

    json j = json::parse(body, nullptr, false);
    if (j.is_discarded() || !j.is_object()) { info.error = "JSON"; return info; }

    info.latest = j.value("tag_name", "");
    if (!info.latest.empty() && (info.latest[0] == 'v' || info.latest[0] == 'V'))
        info.latest.erase(0, 1);

    if (j.contains("assets") && j["assets"].is_array()) {
        for (auto& a : j["assets"]) {
            std::string name = a.value("name", "");
            if (name.size() > 4 && name.compare(name.size() - 4, 4, ".nro") == 0) {
                info.url  = a.value("browser_download_url", "");
                info.size = a.value("size", (uint64_t)0);
                break;
            }
        }
    }

    info.checked   = true;
    info.available = !info.url.empty() && isNewer(info.latest, APP_VERSION);
    return info;
}

bool installUpdate(const UpdateInfo& info, const std::string& selfPath, const ProgressCb& cb) {
    std::string tmp = selfPath + ".new";
    std::string bak = selfPath + ".bak";

    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;

    CURL* c = curl_easy_init();
    if (!c) { fclose(f); remove(tmp.c_str()); return false; }

    DlCtx ctx{&cb, info.size};
    commonOpts(c);
    curl_easy_setopt(c, CURLOPT_URL, info.url.c_str());
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, writeToFile);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, xferInfo);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &ctx);

    CURLcode rc   = curl_easy_perform(c);
    long     code = 0;
    curl_off_t got = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_getinfo(c, CURLINFO_SIZE_DOWNLOAD_T, &got);
    curl_easy_cleanup(c);
    fclose(f);

    bool ok = (rc == CURLE_OK && code == 200 && got > 0);
    if (ok && info.size > 0 && (uint64_t)got != info.size) ok = false;
    if (!ok) { remove(tmp.c_str()); return false; }

    remove(bak.c_str());
    if (rename(selfPath.c_str(), bak.c_str()) != 0) { remove(tmp.c_str()); return false; }
    if (rename(tmp.c_str(), selfPath.c_str()) != 0) {
        rename(bak.c_str(), selfPath.c_str());
        remove(tmp.c_str());
        return false;
    }
    remove(bak.c_str());
    return true;
}