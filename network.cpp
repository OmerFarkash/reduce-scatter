#include "network.hpp"

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <thread>
#include <chrono>
#include <stdexcept>
#include <string>
#include <cstring>

std::vector<int> build_mesh(int rank, int n, int base_port) {
    std::vector<int> fds(static_cast<size_t>(n), -1);

    // --- Open this node's server socket ---
    int server_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0)
        throw std::runtime_error("socket() failed");

    int opt = 1;
    if (::setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0)
        throw std::runtime_error("setsockopt(SO_REUSEADDR) failed");
    if (::setsockopt(server_fd, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt)) < 0)
        throw std::runtime_error("setsockopt(SO_REUSEPORT) failed");

    struct sockaddr_in address;
    std::memset(&address, 0, sizeof(address));
    address.sin_family      = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port        = htons(static_cast<uint16_t>(base_port + rank));

    if (::bind(server_fd, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) < 0)
        throw std::runtime_error("bind() failed for rank " + std::to_string(rank));

    if (::listen(server_fd, n) < 0)
        throw std::runtime_error("listen() failed");

    // --- Phase 1: accept connections from every peer with rank < self ---
    // Those peers will connect to us first and send their rank as a greeting.
    for (int i = 0; i < rank; ++i) {
        struct sockaddr_in peer_addr;
        socklen_t peer_len = sizeof(peer_addr);
        int peer_fd = ::accept(server_fd,
                               reinterpret_cast<struct sockaddr*>(&peer_addr),
                               &peer_len);
        if (peer_fd < 0)
            throw std::runtime_error("accept() failed");

        int peer_rank  = -1;
        size_t n_read  = 0;
        char*  buf     = reinterpret_cast<char*>(&peer_rank);
        while (n_read < sizeof(peer_rank)) {
            ssize_t ret = ::read(peer_fd, buf + n_read, sizeof(peer_rank) - n_read);
            if (ret <= 0)
                throw std::runtime_error("read() greeting failed");
            n_read += static_cast<size_t>(ret);
        }
        fds[peer_rank] = peer_fd;
    }

    // --- Phase 2: connect to every peer with rank > self ---
    for (int i = rank + 1; i < n; ++i) {
        struct sockaddr_in serv_addr;
        std::memset(&serv_addr, 0, sizeof(serv_addr));
        serv_addr.sin_family = AF_INET;
        serv_addr.sin_port   = htons(static_cast<uint16_t>(base_port + i));
        if (::inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr) <= 0)
            throw std::runtime_error("inet_pton() failed");

        int sock = -1;
        while (true) {
            sock = ::socket(AF_INET, SOCK_STREAM, 0);
            if (sock < 0)
                throw std::runtime_error("socket() failed in connect loop");
            if (::connect(sock,
                          reinterpret_cast<struct sockaddr*>(&serv_addr),
                          sizeof(serv_addr)) == 0)
                break;
            ::close(sock);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        // Send greeting so the acceptor can map the fd to our rank
        size_t     n_written = 0;
        const char* wbuf     = reinterpret_cast<const char*>(&rank);
        while (n_written < sizeof(rank)) {
            ssize_t ret = ::write(sock, wbuf + n_written, sizeof(rank) - n_written);
            if (ret <= 0)
                throw std::runtime_error("write() greeting failed");
            n_written += static_cast<size_t>(ret);
        }
        fds[i] = sock;
    }

    ::close(server_fd);
    return fds;
}
