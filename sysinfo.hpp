#pragma once
#include <string>

struct CpuInfo {
    std::string model_name;      // e.g. "Intel(R) Xeon(R) Gold 5220R"
    int         physical_cores;  // total physical cores (sockets × cores/socket)
    long        l3_cache_kb;     // L3 size in KB, -1 if unknown
};

// Queries the local CPU by parsing lscpu output.
// Never throws; falls back to "Unknown" on parse failure.
CpuInfo query_cpu_info();
