#include "worker.hpp"
#include "network.hpp"
#include "reduce_scatter.hpp"
#include <vector>
#include <iostream>
#include <chrono>
#include <unistd.h>

// ---------------------------------------------------------------------------
// Correctness entry-point: returns the full result array
// ---------------------------------------------------------------------------
std::vector<float> run_worker(int rank, int n, size_t size, int seed) {
    std::vector<int> fds = build_mesh(rank, n);

    std::vector<float> input(size);
    for (size_t i = 0; i < size; ++i)
        input[i] = static_cast<float>(seed + rank + static_cast<int>(i));

    const size_t chunk         = size / static_cast<size_t>(n);
    const size_t remainder     = size % static_cast<size_t>(n);
    const size_t my_chunk_size = (rank == n - 1) ? (chunk + remainder) : chunk;
    std::vector<float> recv_buffer(static_cast<size_t>(n - 1) * my_chunk_size);

    auto t0 = std::chrono::steady_clock::now();
    reduce_scatter_allgather(rank, fds, input, recv_buffer);
    auto t1 = std::chrono::steady_clock::now();

    std::chrono::duration<double, std::milli> ms = t1 - t0;
    std::cout << "Node " << rank << " finished in " << ms.count() << " ms.\n";

    for (int fd : fds)
        if (fd != -1) close(fd);

    return input;
}

// ---------------------------------------------------------------------------
// Benchmark entry-point: writes time_ms back to parent via pipe.
// Does not return the result vector to avoid a large heap copy per child.
// ---------------------------------------------------------------------------
void run_worker_bench(int rank, int n, size_t size, int seed, int pipe_write_fd) {
    std::vector<int> fds = build_mesh(rank, n);

    std::vector<float> input(size);
    for (size_t i = 0; i < size; ++i)
        input[i] = static_cast<float>(seed + rank + static_cast<int>(i));

    const size_t chunk         = size / static_cast<size_t>(n);
    const size_t remainder     = size % static_cast<size_t>(n);
    const size_t my_chunk_size = (rank == n - 1) ? (chunk + remainder) : chunk;
    std::vector<float> recv_buffer(static_cast<size_t>(n - 1) * my_chunk_size);

    auto t0 = std::chrono::steady_clock::now();
    reduce_scatter_allgather(rank, fds, input, recv_buffer);
    auto t1 = std::chrono::steady_clock::now();

    double time_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    // Write timing back to parent; loop until all bytes sent
    const char* buf  = reinterpret_cast<const char*>(&time_ms);
    size_t      left = sizeof(time_ms);
    while (left > 0) {
        ssize_t written = write(pipe_write_fd, buf, left);
        if (written <= 0) break;
        buf  += written;
        left -= static_cast<size_t>(written);
    }
    close(pipe_write_fd);

    for (int fd : fds)
        if (fd != -1) close(fd);
}
