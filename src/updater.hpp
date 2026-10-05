#pragma once
#include <string>
#include <functional>
#include <cstdint>

struct UpdateInfo {
    bool        checked   = false;
    bool        available = false;
    std::string latest;
    std::string url;
    uint64_t    size      = 0;
    std::string error;
};

using ProgressCb = std::function<void(double now, double total)>;

bool       isNewer(const std::string& remote, const std::string& local);
UpdateInfo checkForUpdate();
bool       installUpdate(const UpdateInfo& info, const std::string& selfPath, const ProgressCb& cb);