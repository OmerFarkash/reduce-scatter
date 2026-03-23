#include "worker.hpp"
#include "sysinfo.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <string>
#include <unistd.h>
#include <sys/wait.h>

// ---------------------------------------------------------------------------
// Sweep parameters
// ---------------------------------------------------------------------------
static const std::vector<int>    NODE_COUNTS  = {2, 4, 8, 16};
static const std::vector<size_t> ARRAY_SIZES  = {
    1UL << 20,   //   4 MB
    1UL << 22,   //  16 MB
    1UL << 24,   //  64 MB
    1UL << 26,   // 256 MB
};
static constexpr int SEED = 1;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

// Derive the "naive" bandwidth baseline from a measured RS+AG run.
//   RS+AG bytes/node = 2*(N-1)/N * S * sizeof(float)
//   Naive  bytes/node = (N-1) * S * sizeof(float)   (send full array to N-1 peers)
//
//   theory_frac = RS+AG / Naive = 2/N
//
//   naive_est_ms = naive_bytes / bandwidth
//               = (N-1)*S*4 / (rs_bytes / rs_ms)
//               = rs_ms * (N-1)*S*4 / (2*(N-1)/N * S * 4)
//               = rs_ms * N/2
static double naive_estimate_ms(int n, double rs_ms) {
    return rs_ms * static_cast<double>(n) / 2.0;
}

static double throughput_mbs(int n, size_t s, double ms) {
    // Effective bytes moved per node during RS+AG (send side)
    double bytes = 2.0 * static_cast<double>(n - 1) / static_cast<double>(n)
                 * static_cast<double>(s) * sizeof(float);
    return (bytes / (1024.0 * 1024.0)) / (ms / 1000.0);
}

// Fork N children. Each child calls run_worker_bench and writes time_ms to its pipe.
// Parent collects all times and returns the max (slowest node = bottleneck).
static double run_sweep_point(int n, size_t size) {
    std::vector<int>   read_fds(static_cast<size_t>(n));
    std::vector<pid_t> pids    (static_cast<size_t>(n));

    for (int rank = 0; rank < n; ++rank) {
        int pfd[2];
        if (pipe(pfd) < 0) { perror("pipe"); exit(EXIT_FAILURE); }

        pid_t pid = fork();
        if (pid < 0) { perror("fork"); exit(EXIT_FAILURE); }

        if (pid == 0) {          // --- child ---
            close(pfd[0]);
            run_worker_bench(rank, n, size, SEED, pfd[1]);
            exit(EXIT_SUCCESS);
        } else {                 // --- parent ---
            close(pfd[1]);
            read_fds[rank] = pfd[0];
            pids   [rank]  = pid;
        }
    }

    // Collect timing from each child
    double max_ms = 0.0;
    for (int rank = 0; rank < n; ++rank) {
        double time_ms = 0.0;
        char*  buf     = reinterpret_cast<char*>(&time_ms);
        size_t n_read  = 0;
        while (n_read < sizeof(time_ms)) {
            ssize_t ret = read(read_fds[rank], buf + n_read, sizeof(time_ms) - n_read);
            if (ret <= 0) break;
            n_read += static_cast<size_t>(ret);
        }
        close(read_fds[rank]);
        if (time_ms > max_ms) max_ms = time_ms;
    }

    for (int rank = 0; rank < n; ++rank)
        waitpid(pids[rank], nullptr, 0);

    return max_ms; // wall-clock time = slowest node (barrier determines completion)
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------
int main() {
    CpuInfo cpu = query_cpu_info();

    // Header
    printf("\n");
    printf("== %s | %d Physical Cores | L3: ",
           cpu.model_name.c_str(), cpu.physical_cores);
    if (cpu.l3_cache_kb > 0)
        printf("%.1f MB ==\n", static_cast<double>(cpu.l3_cache_kb) / 1024.0);
    else
        printf("Unknown ==\n");
    printf("\n");

    // Column headers
    printf(" %-4s | %-10s | %-11s | %-14s | %-14s | %-15s\n",
           "N", "Data (MB)", "Theory Frac", "RS+AG (ms)", "Naive est (ms)", "Throughput (MB/s)");
    printf("------+------------+-------------+----------------+----------------+-----------------\n");

    for (int n : NODE_COUNTS) {
        struct Row {
            double data_mb, theory_frac, rs_ms, naive_ms, tput;
            const char* verdict;
        };
        std::vector<Row> rows;
        double max_tput = -1.0;
        double min_tput = 1e9;

        // Collect all sizes for this N group
        for (size_t s : ARRAY_SIZES) {
            Row r;
            r.data_mb     = static_cast<double>(s) * sizeof(float) / (1024.0 * 1024.0);
            r.theory_frac = 2.0 / static_cast<double>(n);  // RS+AG / Naive send fraction
            r.rs_ms       = run_sweep_point(n, s);
            r.naive_ms    = naive_estimate_ms(n, r.rs_ms);
            r.tput        = throughput_mbs(n, s, r.rs_ms);
            r.verdict     = (r.rs_ms < r.naive_ms - 0.01) ? "<- WINNING" : "<- no gain";

            if (r.tput > max_tput) max_tput = r.tput;
            if (r.tput < min_tput) min_tput = r.tput;
            
            rows.push_back(r);
        }

        // Print the group, coloring the best and worst
        for (const auto& r : rows) {
            const char* color_start = "";
            const char* color_end   = "";
            const char* tag         = "";

            if (r.tput == max_tput) {
                color_start = "\033[32m"; // Green
                color_end   = "\033[0m";
                tag         = "  <-- BEST";
            } else if (r.tput == min_tput) {
                color_start = "\033[31m"; // Red
                color_end   = "\033[0m";
                tag         = "  <-- WORST";
            }

            printf("%s %-4d | %-10.2f | %-11.2f | %-14.2f | %-14.2f | %-15.2f  %s%s%s\n",
                   color_start, n, r.data_mb, r.theory_frac, r.rs_ms, r.naive_ms, r.tput, r.verdict, tag, color_end);
        }
        printf("------+------------+-------------+----------------+----------------+-----------------\n");
    }

    printf("\nTheory Frac = 2/N  (fraction of bytes a naive all-broadcast would send)\n");
    printf("Naive est   = RS+AG_time * N/2  (back-projected cost at same bandwidth)\n");
    printf("WINNING when RS+AG time < Naive est. N=2 is always equal (2/2 = 1, no gain).\n\n");

    return EXIT_SUCCESS;
}
