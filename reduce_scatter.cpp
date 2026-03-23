#include "reduce_scatter.hpp"
#include "io.hpp"

#include <vector>
#include <span>
#include <future>
#include <thread>

// ---------------------------------------------------------------------------
// Internal async wrappers (not part of the public API)
// ---------------------------------------------------------------------------

template <typename T>
static std::future<void> send_async(int fd, std::span<T> data) {
    return std::async(std::launch::async, [fd, data]() {
        send_span(fd, std::span<const T>(data));
    });
}

template <typename T>
static std::future<void> receive_async(int fd, std::span<T> buffer) {
    return std::async(std::launch::async, [fd, buffer]() {
        recv_span(fd, buffer);
    });
}

// ---------------------------------------------------------------------------
// Scatter-send: each node sends chunk i of its local input to peer i
// ---------------------------------------------------------------------------

template <typename T>
static void scatter_send(int id,
                         const std::vector<int>& fds,
                         std::vector<T>&          input,
                         size_t                   chunk,
                         size_t                   remainder,
                         std::vector<std::future<void>>& send_tasks) {
    const size_t n         = fds.size();
    const size_t last_node = n - 1;

    for (size_t i = 0; i < n; ++i) {
        if (i == (size_t)id) continue;
        size_t start      = i * chunk;
        size_t chunk_size = (i == last_node) ? (chunk + remainder) : chunk;
        send_tasks.push_back(send_async(fds[i], std::span<T>(input.data() + start, chunk_size)));
    }
}

// ---------------------------------------------------------------------------
// Scatter-receive: collect all copies of our chunk, then reduce in-place
// recv_buffer must be pre-allocated to (n-1) * my_chunk_size elements.
// ---------------------------------------------------------------------------

template <typename T>
static void scatter_receive_and_calc(int id,
                                     const std::vector<int>& fds,
                                     std::vector<T>&          input,
                                     size_t                   chunk,
                                     size_t                   remainder,
                                     std::vector<T>&          recv_buffer) {
    const size_t n             = fds.size();
    const size_t last_node     = n - 1;
    const size_t my_chunk_size = ((size_t)id == last_node) ? (chunk + remainder) : chunk;
    const size_t my_start      = (size_t)id * chunk;

    std::vector<std::future<void>> recv_tasks;
    recv_tasks.reserve(n - 1);

    size_t offset = 0;
    for (size_t i = 0; i < n; ++i) {
        if (i == (size_t)id) continue;
        recv_tasks.push_back(
            receive_async(fds[i], std::span<T>(recv_buffer.data() + offset, my_chunk_size)));
        offset += my_chunk_size;
    }

    // Barrier: wait until every peer's copy of our chunk has arrived
    for (auto& t : recv_tasks) t.wait();

    // Reduce all received copies into our slice of input
    offset = 0;
    for (size_t peer = 0; peer < n - 1; ++peer) {
        for (size_t k = 0; k < my_chunk_size; ++k)
            input[my_start + k] += recv_buffer[offset++];
    }
}

// ---------------------------------------------------------------------------
// All-gather: broadcast our computed slice; receive everyone else's
// ---------------------------------------------------------------------------

template <typename T>
static void all_gather(int id,
                       const std::vector<int>& fds,
                       std::vector<T>&          input,
                       size_t                   chunk,
                       size_t                   remainder,
                       std::vector<std::future<void>>& active_sends) {
    const size_t n             = fds.size();
    const size_t last_node     = n - 1;
    const size_t my_chunk_size = ((size_t)id == last_node) ? (chunk + remainder) : chunk;
    const size_t my_start      = (size_t)id * chunk;

    std::span<T> my_slice(input.data() + my_start, my_chunk_size);

    // Fire-and-forget sends (awaited by the caller after all_gather returns)
    for (size_t i = 0; i < n; ++i) {
        if (i != (size_t)id)
            active_sends.push_back(send_async(fds[i], my_slice));
    }

    // Receive every peer's computed slice directly into the right offset of input
    std::vector<std::future<void>> recv_tasks;
    recv_tasks.reserve(n - 1);
    for (size_t i = 0; i < n; ++i) {
        if (i == (size_t)id) continue;
        size_t peer_start      = i * chunk;
        size_t peer_chunk_size = (i == last_node) ? (chunk + remainder) : chunk;
        recv_tasks.push_back(
            receive_async(fds[i],
                          std::span<T>(input.data() + peer_start, peer_chunk_size)));
    }

    // Barrier: input is fully populated once this returns
    for (auto& t : recv_tasks) t.wait();
}

// ---------------------------------------------------------------------------
// Public API definition
// ---------------------------------------------------------------------------

template <typename T>
void reduce_scatter_allgather(int rank,
                              const std::vector<int>& fds,
                              std::vector<T>&          input,
                              std::vector<T>&          recv_buffer) {
    const size_t n         = fds.size();
    const size_t chunk     = input.size() / n;
    const size_t remainder = input.size() % n;

    // active_sends collects all background send futures from both phases so we
    // can wait for them before returning (input memory must remain valid).
    std::vector<std::future<void>> active_sends;
    active_sends.reserve((n - 1) * 2);

    scatter_send             (rank, fds, input, chunk, remainder, active_sends);
    scatter_receive_and_calc (rank, fds, input, chunk, remainder, recv_buffer);
    
    // Barrier: ensure Phase 1 sends are complete so we don't interleave
    //Phase 2 writes on the same TCP sockets from concurrent threads.
    for (auto& t : active_sends) t.wait();
    active_sends.clear();

    all_gather               (rank, fds, input, chunk, remainder, active_sends);

    for (auto& t : active_sends) t.wait();
}

// ---------------------------------------------------------------------------
// Explicit instantiation for float
// ---------------------------------------------------------------------------
template void reduce_scatter_allgather<float>(
    int, const std::vector<int>&, std::vector<float>&, std::vector<float>&);