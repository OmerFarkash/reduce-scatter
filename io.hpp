#pragma once
#include <span>

// Zero-copy socket I/O.
// Looping send/recv that guarantees all bytes are transferred.
template <typename T>
void send_span(int fd, std::span<const T> data);

template <typename T>
void recv_span(int fd, std::span<T> data);
