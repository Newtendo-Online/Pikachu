#include "network.hpp"
#include "config.hpp"
#include <switch.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <cstdio>
#include <cerrno>
#include <cstring>
#include <sys/stat.h>
#include <string>

namespace {
constexpr const char* dir = "sdmc:/atmosphere/hosts";
constexpr const char* paths[] = {
    "sdmc:/atmosphere/hosts/sysmmc.txt",
    "sdmc:/atmosphere/hosts/emummc.txt"
};
constexpr const char* backups[] = {
    "sdmc:/atmosphere/hosts/sysmmc.pikachu.bak",
    "sdmc:/atmosphere/hosts/emummc.pikachu.bak"
};
constexpr const char* marker = "# Pikachu Newtendo managed\n";

bool readFile(const char* path, std::string& data) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char buf[4096];
    data.clear();
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) != 0) {
        data.append(buf, n);
        if (data.size() > 1024 * 1024) { fclose(f); return false; }
    }
    bool ok = !ferror(f);
    fclose(f);
    return ok;
}
bool exists(const char* path) {
    struct stat st{};
    return stat(path, &st) == 0;
}
bool managed(const std::string& data) { return data.compare(0, strlen(marker), marker) == 0; }
// Write to a temporary file before replacing the destination.
bool writeFile(const char* path, const std::string& data) {
    std::string tmp = std::string(path) + ".pikachu.tmp";
    std::string old = std::string(path) + ".pikachu.old";
    if (exists(old.c_str())) return false; // Preserve a previous interrupted write.
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    if (fclose(f) != 0) ok = false;
    if (!ok) { remove(tmp.c_str()); return false; }
    bool hadOriginal = exists(path);
    if (hadOriginal && rename(path, old.c_str()) != 0) {
        remove(tmp.c_str()); return false;
    }
    if (rename(tmp.c_str(), path) != 0) {
        if (hadOriginal) rename(old.c_str(), path);
        remove(tmp.c_str()); return false;
    }
    fsdevCommitDevice("sdmc");
    if (hadOriginal) remove(old.c_str());
    return true;
}
bool ensureDir(const char* path) {
    return mkdir(path, 0777) == 0 || errno == EEXIST;
}
bool enableDnsMitm() {
    const char* path = "sdmc:/atmosphere/config/system_settings.ini";
    if (!ensureDir("sdmc:/atmosphere/config")) return false;
    std::string input;
    if (exists(path) && !readFile(path, input)) return false;
    std::string output;
    bool inSection = false, found = false;
    auto addKeys = [&]() {
        output += "enable_dns_mitm = u8!0x1\nadd_defaults_to_dns_hosts = u8!0x1\n";
    };
    size_t pos = 0;
    while (pos < input.size()) {
        size_t end = input.find('\n', pos);
        if (end == std::string::npos) end = input.size();
        std::string line = input.substr(pos, end - pos);
        size_t first = line.find_first_not_of(" \t\r");
        std::string trimmed = first == std::string::npos ? "" : line.substr(first);
        if (!trimmed.empty() && trimmed[0] == '[') {
            if (inSection) addKeys();
            inSection = trimmed.compare(0, 12, "[atmosphere]") == 0;
            if (inSection) found = true;
        }
        bool key = inSection &&
            (trimmed.compare(0, 15, "enable_dns_mitm") == 0 ||
             trimmed.compare(0, strlen("add_defaults_to_dns_hosts"), "add_defaults_to_dns_hosts") == 0);
        if (!key) { output += line; output += '\n'; }
        pos = end + 1;
    }
    if (inSection) addKeys();
    if (!found) { output += "[atmosphere]\n"; addKeys(); }
    return writeFile(path, output);
}

std::string buildHosts(const std::string& ip) {
    // Host patterns and explicit exceptions from the supplied source.
    static const char* hosts[] = {
        "*.nintendo.com", "*.nintendo.co.jp", "accounts.nintendo.com",
        "api.accounts.nintendo.com", "m-lp1.baas.nintendo.com",
        "e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com",
        "cdn-image-e0d67c509fb203858ebcb2fe3f88c2aa.baas.nintendo.com",
        "capi.lp1.op2.nintendo.net", "storage.hac.lp1.scsi.srv.nintendo.net",
        "val.hac.penne.srv.nintendo.net", "god.hac.lp1.penne.srv.nintendo.net",
        "dauth-lp1.ndas.srv.nintendo.net", "aauth.hac.lp1.ndas.srv.nintendo.net",
        "*.srv.nintendo.net", "*srv.nintendo.net", "g2*.s.n.srv.nintendo.net",
        "g23380901-lp1.s.n.srv.nintendo.net", "g2ee2e300-lp1.s.n.srv.nintendo.net",
        "g26cfaf00-lp1.s.n.srv.nintendo.net", "g20de2100-lp1.s.n.srv.nintendo.net",
        "t-dce9377b-lp1.lp1.t.npln.srv.nintendo.net",
        "t-adf89f68-lp1.lp1.t.npln.srv.nintendo.net",
        "gw.hac.lp1.vermillion.srv.nintendo.net", "val.hac.lp1.penne.srv.nintendo.net",
        "fro-3.hac.lp1.penne.srv.nintendo.net", "dragons.hac.lp1.dragons.nintendo.net",
        "*.npln.nintendo.net", "gamesync.npln.nintendo.net",
        "conntest.nintendowifi.net", "ctest.cdn.nintendo.net"
    };
    std::string out = marker;
    for (const char* host : hosts) out += ip + " " + host + "\n";
    out += "0.0.0.0 receive-%.dg.srv.nintendo.net\n";
    out += "0.0.0.0 receive-%.er.srv.nintendo.net\n";
    return out;
}
bool serverIp(std::string& ip) {
    ip = NEWTENDO_SERVER_IP;
    in_addr addr{};
    return inet_pton(AF_INET, ip.c_str(), &addr) == 1;
}
}
NetworkMode currentNetworkMode() {
    std::string data;
    for (const char* path : paths)
        if (readFile(path, data) && managed(data)) return NetworkMode::Newtendo;
    return NetworkMode::Nintendo;
}
NetworkResult applyNetworkMode(NetworkMode mode) {
    if (!ensureDir("sdmc:/atmosphere") || !ensureDir(dir))
        return {false, "Could not create the hosts directory."};
    std::string ip;
    if (mode == NetworkMode::Newtendo && !serverIp(ip))
        return {false, "Missing or invalid IPv4 address in config.hpp."};
    std::string output = mode == NetworkMode::Newtendo ? buildHosts(ip) : "";
    for (int i = 0; i < 2; ++i) {
        std::string data;
        bool present = exists(paths[i]);
        if (present && !readFile(paths[i], data))
            return {false, "Could not read the hosts file."};
        if (mode == NetworkMode::Newtendo) {
            // Keep the original file once, including across repeated activations.
            if (present && !managed(data)) {
                if (exists(backups[i]) || !writeFile(backups[i], data))
                    return {false, "Could not back up hosts or a backup already exists."};
            }
            if (!writeFile(paths[i], output))
                return {false, "Could not write hosts. Check the SD card."};
        } else if (present && managed(data)) {
            if (exists(backups[i])) {
                std::string original;
                if (!readFile(backups[i], original) || !writeFile(paths[i], original))
                    return {false, "Could not restore hosts."};
                // Keep the backup until the restored file has been committed.
                fsdevCommitDevice("sdmc");
                remove(backups[i]);
            } else if (remove(paths[i]) != 0) {
                return {false, "Could not remove hosts."};
            }
        }
        fsdevCommitDevice("sdmc");
    }
    if (!enableDnsMitm()) return {false, "Could not configure Atmosphere DNS."};
    fsdevCommitDevice("sdmc");
    return {true, "Configuration saved. Restart Atmosphere to apply."};
}
