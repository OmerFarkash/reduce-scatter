#pragma once
#include <vector>

// Performs an in-place distributed all-reduce (element-wise sum) across n nodes.
//
// Prerequisites:
//   - fds[i]  : connected socket fd to peer i (fds[rank] == -1).
//   - input   : this node's local array (size must be identical on every node).
//   - recv_buffer : pre-allocated scratch space of size (n-1) * my_chunk_size.
//
// On return, input holds the element-wise sum across all nodes.
template <typename T>
void reduce_scatter_allgather(int rank,
                              const std::vector<int>& fds,
                              std::vector<T>& input,
                              std::vector<T>& recv_buffer);
