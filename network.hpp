#pragma once
#include <vector>

// Establishes a fully-connected TCP mesh among n nodes.
// Returns fds[i] = socket fd to peer i; fds[rank] == -1 (self, unused).
std::vector<int> build_mesh(int rank, int n, int base_port = 9000);
