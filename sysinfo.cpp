#include "sysinfo.hpp"

#include <cstdio>
#include <string>
#include <sstream>

// Parse a single integer that appears after the first ':' on the given line.
static long parse_long_after_colon(const std::string& line) {
    auto pos = line.find(':');
    if (pos == std::string::npos) return -1;
    try { return std::stol(line.substr(pos + 1)); }
    catch (...) { return -1; }
}

CpuInfo query_cpu_info() {
    CpuInfo info{ "Unknown", 1, -1 };

    FILE* fp = popen("lscpu 2>/dev/null", "r");
    if (!fp) return info;

    int  cores_per_socket = 1;
    int  sockets          = 1;

    char buf[512];
    while (fgets(buf, sizeof(buf), fp)) {
        std::string line(buf);

        auto starts = [&](const char* prefix) {
            return line.rfind(prefix, 0) == 0;
        };

        if (starts("Model name:") || starts("Model Name:")) {
            auto pos = line.find(':');
            if (pos != std::string::npos) {
                info.model_name = line.substr(pos + 1);
                // Trim leading whitespace and trailing newline
                auto first = info.model_name.find_first_not_of(" \t");
                auto last  = info.model_name.find_last_not_of(" \t\r\n");
                if (first != std::string::npos)
                    info.model_name = info.model_name.substr(first, last - first + 1);
            }
        } else if (starts("Core(s) per socket:")) {
            long v = parse_long_after_colon(line);
            if (v > 0) cores_per_socket = static_cast<int>(v);
        } else if (starts("Socket(s):")) {
            long v = parse_long_after_colon(line);
            if (v > 0) sockets = static_cast<int>(v);
        } else if (starts("L3 cache:")) {
            // Value may be "28160K" or "27.5M" etc.
            auto pos = line.find(':');
            if (pos != std::string::npos) {
                std::string val = line.substr(pos + 1);
                try {
                    size_t idx;
                    long kb = std::stol(val, &idx);
                    // Check unit suffix
                    while (idx < val.size() && val[idx] == ' ') ++idx;
                    if (idx < val.size() && (val[idx] == 'M' || val[idx] == 'm'))
                        kb *= 1024;
                    info.l3_cache_kb = kb;
                } catch (...) {}
            }
        }
    }

    pclose(fp);
    info.physical_cores = cores_per_socket * sockets;
    return info;
}
