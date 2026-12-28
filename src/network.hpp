#pragma once
#include <string>

enum class NetworkMode { Newtendo, Nintendo };
struct NetworkResult {
    bool ok;
    std::string message;
};
// Server IPv4 is defined in config.hpp.
NetworkMode currentNetworkMode();
NetworkResult applyNetworkMode(NetworkMode mode);
