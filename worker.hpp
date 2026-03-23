#pragma once

#include <cstddef>
#include <vector>

// run_worker: builds the socket mesh, runs the algorithm, returns summed array.
std::vector<float> run_worker(int rank, int n, size_t size, int seed);

// run_worker_bench: like run_worker but writes time_ms (double) to pipe_write_fd
// instead of returning the result vector. Used by the benchmark driver.
void run_worker_bench(int rank, int n, size_t size, int seed, int pipe_write_fd);

