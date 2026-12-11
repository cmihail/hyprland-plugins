#pragma once

// Messages to the rusty-radial-menu daemon, one per datagram. Coordinates are monitor-local and
// logical, and formatted without the locale so the daemon always parses them.

#include <charconv>
#include <cstdlib>
#include <string>

namespace RadialMenu {

inline std::string formatNumber(double v) {
    char buf[32];
    const auto res = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::fixed, 1);
    return res.ec == std::errc{} ? std::string(buf, res.ptr) : "0.0";
}

inline std::string openMessage(const std::string& monitor, double x, double y) {
    return "open " + monitor + " " + formatNumber(x) + " " + formatNumber(y);
}

// Must match the path the daemon binds.
inline std::string socketPath() {
    const char* dir = std::getenv("XDG_RUNTIME_DIR");
    return dir && *dir ? std::string(dir) + "/rusty-radial-menu.sock" : "";
}

}
