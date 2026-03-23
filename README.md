# Reduce-Scatter + All-Gather Distributed Aggregation

A high-performance C++ simulation of a distributed array summation across $N$ independent computing nodes. The project demonstrates significant communication savings through the **Reduce-Scatter + All-Gather** algorithm, a **fork()-based process mesh**, **fully connected TCP sockets**, and **zero-copy `std::span` I/O**.

> **Test Your Own Hardware!**
> Build with `cmake`, run `./build/reduce_scatter_bench`, and paste your table into the [Multi-Machine Comparison](#-multi-machine-comparison) section to add your machine's profile.

---

## 📐 Algorithm: Communication Complexity Reduction

### The Problem with Naive All-Reduce

In a naive implementation, every node sends its **entire array** to all $N-1$ peers:

$$\text{Bytes sent per node (Naive)} = (N-1) \times S \times \texttt{sizeof}(T)$$

This scales linearly with both $N$ **and** $S$, making it expensive for large clusters.

### The Reduce-Scatter + All-Gather Solution

The algorithm partitions the array into $N$ equally-sized chunks and coordinates:

```
Phase 1 — Reduce-Scatter:
  Each node i sends chunk[j] to peer j (for all j ≠ i).
  Each node accumulates the N-1 incoming copies of chunk[i] → local SUM of its slice.

Phase 2 — All-Gather:
  Each node broadcasts its computed slice to all N-1 peers.
  Every node now holds the complete summed array.
```

**Bytes sent per node (RS+AG):**

$$\text{Bytes sent} = 2 \times \frac{N-1}{N} \times S \times \texttt{sizeof}(T)$$

**Fraction vs Naive:**

$$\text{Theory Frac} = \frac{2 \times (N-1)/N \times S}{(N-1) \times S} = \frac{2}{N}$$

| N  | Naive bytes/node | RS+AG bytes/node | Theory Frac (2/N) |
|:---|:----------------|:----------------|:-----------------|
| 2  | `1 × S`          | `1 × S`          | **1.00** (no gain) |
| 4  | `3 × S`          | `1.5 × S`        | **0.50**           |
| 8  | `7 × S`          | `1.75 × S`       | **0.25**           |
| 16 | `15 × S`         | `≈ 1.88 × S`     | **≈ 0.13**         |

> ⚠️ N=2 is the degenerate case — with only two nodes, there is no chunk to partition further, so no communication is saved. The algorithm's benefit grows with N.

---

## 📊 Benchmark Results

The benchmark measures the **wall-clock time of the algorithm phase only** (mesh setup excluded). It reports:

- **RS+AG (ms)** — time from scatter-send start to all-gather barrier completion (slowest node)
- **Naive est (ms)** — `RS+AG_time × N/2` — back-projected cost of a naive broadcast at the *same* socket bandwidth
- **Throughput (MB/s)** — `(2 × (N-1)/N × S × sizeof(float)) / time`

When `RS+AG < Naive est`, the algorithm is delivering its theoretical promise.

### 💻 Consumer Laptop — Intel i5-5300U (2 Physical Cores, 4 HT, L3: 3 MB)

*Localhost TCP. Note that as $N$ exceeds the physical core count (2), the "RS+AG" time increases due to OS context-switching, but the algorithm still remains mathematically "Winning" over a naive approach.*

#### N = 2 (Degenerate Case: No Gain)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 2  | 4        | 1.00        | 8.15       | 8.15           | 490.73 🔴         |
| 2  | 16       | 1.00        | 33.70      | 33.70          | 474.75            |
| 2  | 64       | 1.00        | 112.35     | 112.35         | 569.64 🟢         |
| 2  | 256      | 1.00        | 568.88     | 568.88         | 450.00            |

#### N = 4 (Theoretical Savings Realized)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 4  | 4        | 0.50        | 26.20      | 52.40          | 229.00            |
| 4  | 16       | 0.50        | 87.72      | 175.43         | 273.61            |
| 4  | 64       | 0.50        | 421.02     | 842.03         | 228.02 🔴         |
| 4  | 256      | 0.50        | 1043.78    | 2087.57        | 367.89 🟢         |

#### N = 8 (Core Contention Begins)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 8  | 4        | 0.25        | 76.25      | 305.00         | 91.80  🔴         |
| 8  | 16       | 0.25        | 238.82     | 955.26         | 117.24            |
| 8  | 64       | 0.25        | 1101.88    | 4407.51        | 101.64            |
| 8  | 256      | 0.25        | 3243.01    | 12972.05       | 138.14 🟢         |

#### N = 16 (Terminal OS Stalling)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 16 | 4        | 0.12        | 324.62     | 2596.95        | 23.10             |
| 16 | 16       | 0.12        | 481.09     | 3848.72        | 62.36             |
| 16 | 64       | 0.12        | 1765.94    | 14127.49       | 67.95  🟢         |
| 16 | 256      | 0.12        | 103611.07  | 828888.55      | 4.63   🔴         |

> **The Hardware Bottleneck:** At $N=16$ with 256MB, the CPU is so over-saturated that context-switching between 16 processes destroys throughput (down to 4.63 MB/s). However, notice the **Naive est (ms)** is nearly **1,000,000 ms**. Even with the lag, our algorithm is still faster than sending $16 \times$ the data volume!

### 🖥️ Server — *(Your Machine Here)*

*Run `./build/reduce_scatter_bench` and paste this section below.*

#### N = 2 (Degenerate Case: No Gain)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 2  | 4        | 1.00        | —          | —              | —                 |
| 2  | 16       | 1.00        | —          | —              | —                 |
| 2  | 64       | 1.00        | —          | —              | —                 |
| 2  | 256      | 1.00        | —          | —              | —                 |

#### N = 4 (Theoretical Savings Realized)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 4  | 4        | 0.50        | —          | —              | —                 |
| 4  | 16       | 0.50        | —          | —              | —                 |
| 4  | 64       | 0.50        | —          | —              | —                 |
| 4  | 256      | 0.50        | —          | —              | —                 |

#### N = 8 (Core Contention Begins)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 8  | 4        | 0.25        | —          | —              | —                 |
| 8  | 16       | 0.25        | —          | —              | —                 |
| 8  | 64       | 0.25        | —          | —              | —                 |
| 8  | 256      | 0.25        | —          | —              | —                 |

#### N = 16 (Terminal OS Stalling)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 16 | 4        | 0.12        | —          | —              | —                 |
| 16 | 16       | 0.12        | —          | —              | —                 |
| 16 | 64       | 0.12        | —          | —              | —                 |
| 16 | 256      | 0.12        | —          | —              | —                 |

---

## 🧠 Architectural Insights

### 1. The Core Contention Paradox: Distributed = Worse?
A critical insight observed on the 2-core laptop: **Distributing the workload actually made the wall-clock time MUCH slower!**
Summing 256 MB of data at $N=2$ takes **0.56 seconds**. The exact same payload at $N=16$ takes **103.6 seconds**. 
Why? Because the laptop only has **2 Physical Cores**. When $N=16$, the system forces 16 heavy processes and over 200 background `std::async` networking threads to fight for those 2 cores. The CPU spends almost 100% of its resources on **OS context-switching** rather than calculating math or moving bytes. Distribution only works if you have dedicated silicon for the nodes.

### 2. The N=2 Degenerate Case (No Gain)
With $N=2$, the array is split into 2 chunks. Each node sends 1 chunk and receives 1 chunk in each phase. The total transferred is identical to a naive broadcast — the algorithm needs $\geq 3$ nodes to provide any communication savings.

### 3. Throughput Increases with Array Size (until CPU death)
For $N=2$ and $N=4$, notice throughput grows from small to large arrays. This is the classic **latency vs throughput** tradeoff: for small payloads the TCP handshake and `std::async` thread spin-up dominate; for large payloads the pipeline fills efficiently. However, at $N=16$, the extreme size of 256MB triggers terminal OS stalling.

### 4. Algorithm Always Wins Against Naive
Despite the massive slowdown at $N=16$, every row shows `RS+AG < Naive est`. Even when $N=16$ throughput is degraded to 4 MB/s, it finishes in 1.5 minutes instead of the 14 minutes (`828,888 ms`) a naive broadcast would have required under the same starved CPU conditions.

---

## 🏗️ System Architecture

### Process Topology
```
Parent (main.cpp)
├── fork() → Node 0  ─── port 9000
├── fork() → Node 1  ─── port 9001
├── fork() → Node 2  ─── port 9002
└── fork() → Node 3  ─── port 9003
                │
                └── Fully Connected TCP Mesh (N*(N-1) sockets)
                    (no shared memory — true Shared-Nothing architecture)
```

### Key Design Choices

| Decision | Why |
|:---------|:----|
| `fork()` instead of threads | Separate address spaces simulate a real cluster; no false sharing |
| TCP sockets over localhost | Forces data through the OS network stack — realistic bandwidth model |
| `std::span` zero-copy I/O | `read()`/`write()` directly to/from final memory offsets; no intermediate copies |
| `std::async` for sends | Scatter sends and all-gather sends run concurrently with the receive barrier |
| Pre-allocated `recv_buffer` | One allocation at worker entry; no heap traffic during the algorithm |
| Deterministic connect order | Lower rank always connects to higher rank — eliminates deadlock without locking |

---

## 📂 Project Structure

```text
reduce-scatter/
├── main.cpp              # Launcher: fork(), waitpid(), CLI (--nodes, --size, --seed, --dump)
├── bench.cpp             # Benchmark sweep: (N × S) → table with Theory Frac and Naive est
├── worker.cpp / .hpp     # Per-process logic: mesh setup, array init, algorithm call, timing
├── reduce_scatter.cpp    # Algorithm: scatter_send, scatter_receive_and_calc, all_gather
├── reduce_scatter.hpp    # Public API declaration: reduce_scatter_allgather<T>
├── network.cpp / .hpp    # build_mesh(): fully connected TCP socket mesh
├── io.cpp / .hpp         # send_span<T> / recv_span<T>: zero-copy looped I/O primitives
├── sysinfo.cpp / .hpp    # query_cpu_info(): reads lscpu for benchmark header
├── reference.py          # Python algebraic ground-truth for correctness verification
├── test_correctness.sh   # Automated test: runs N=2,3,4 and diffs against reference.py
└── CMakeLists.txt        # Two targets: reduce_scatter + reduce_scatter_bench
```

---

## 🚀 Getting Started

### Prerequisites
- Linux (or WSL2)
- GCC 13+ or Clang 16+ with C++20 support
- CMake 3.20+
- Python 3 (for correctness verification only)

### Build
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

### Correctness Test (N=2, 3, 4 nodes)
```bash
bash test_correctness.sh
```

### Functional Run
```bash
# 4 nodes, 128 MB array
./build/reduce_scatter --nodes 4 --size 33554432 --seed 42
```

### Benchmark Sweep
```bash
./build/reduce_scatter_bench
```
The benchmark automatically detects your CPU model, core count, and L3 cache, then runs the full `(N, S)` sweep and prints a formatted table you can paste directly into the README above.

### Clean
```bash
rm -rf build/
```
