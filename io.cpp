#include "io.hpp"

#include <unistd.h>
#include <stdexcept>

// ---------------------------------------------------------------------------
// Template definitions
// ---------------------------------------------------------------------------

template <typename T>
void send_span(int fd, std::span<const T> data) {
    const char* ptr       = reinterpret_cast<const char*>(data.data());
    size_t      bytes_left = data.size_bytes();
    while (bytes_left > 0) {
        ssize_t written = ::write(fd, ptr, bytes_left);
        if (written < 0)
            throw std::runtime_error("send_span: write() failed");
        ptr        += written;
        bytes_left -= static_cast<size_t>(written);
    }
}

template <typename T>
void recv_span(int fd, std::span<T> data) {
    char*  ptr       = reinterpret_cast<char*>(data.data());
    size_t bytes_left = data.size_bytes();
    while (bytes_left > 0) {
        ssize_t n = ::read(fd, ptr, bytes_left);
        if (n <= 0)
            throw std::runtime_error("recv_span: read() failed or connection closed");
        ptr        += n;
        bytes_left -= static_cast<size_t>(n);
    }
}

// ---------------------------------------------------------------------------
// Explicit instantiations for float — resolves all call sites in the project
// ---------------------------------------------------------------------------
template void send_span<float>(int, std::span<const float>);
template void recv_span<float>(int, std::span<float>);
