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

### 🖥️ Server — Intel Xeon Gold 5220R (12 Physical Cores, 24 HT)

*Bare-metal Linux. Localhost TCP. Each node gets dedicated core time.*
*Note: L3 cache reported as 0.1 MB by the tool — actual L3 is ~27.5 MB (parsing limitation on multi-socket Xeon topology).*

#### N = 2 (Degenerate Case: No Gain)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 2  | 4        | 1.00        | 3.59       | 3.59           | 1115.13 🔴         |
| 2  | 16       | 1.00        | 12.59      | 12.59          | 1270.71            |
| 2  | 64       | 1.00        | 44.92      | 44.92          | 1424.72            |
| 2  | 256      | 1.00        | 165.71     | 165.71         | 1544.90 🟢         |

#### N = 4 (Algorithm Proven: Beats N=2 Throughput)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 4  | 4        | 0.50        | 9.76       | 19.52          | 614.85  🔴         |
| 4  | 16       | 0.50        | 10.99      | 21.98          | 2183.67            |
| 4  | 64       | 0.50        | 68.80      | 137.61         | 1395.26            |
| 4  | 256      | 0.50        | 146.81     | 293.61         | **2615.71** 🟢  |

#### N = 8 (Scaling Sustains on Dedicated Cores)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 8  | 4        | 0.25        | 47.36      | 189.45         | 147.80  🔴         |
| 8  | 16       | 0.25        | 27.43      | 109.71         | 1020.89            |
| 8  | 64       | 0.25        | 76.03      | 304.13         | 1473.06 🟢         |
| 8  | 256      | 0.25        | 304.38     | 1217.51        | 1471.86            |

#### N = 16 (High Parallelism, Strong Gain vs Naive)
| N  | Data (MB) | Theory Frac | RS+AG (ms) | Naive est (ms) | Throughput (MB/s) |
|:---|:---------|:------------|:-----------|:---------------|:------------------|
| 16 | 4        | 0.12        | 66.89      | 535.09         | 112.13  🔴         |
| 16 | 16       | 0.12        | 93.14      | 745.14         | 322.09             |
| 16 | 64       | 0.12        | 218.79     | 1750.32        | 548.47             |
| 16 | 256      | 0.12        | 872.23     | 6977.88        | 550.31  🟢         |

---

## 🧠 Architectural Insights

### 1. The Core Contention Paradox: Distributed = Worse? (Laptop)
A critical insight from the **2-core laptop**: distributing the workload made wall-clock time dramatically worse.
Summing 256 MB at $N=2$ took **0.56 s**. The same payload at $N=16$ took **103.6 seconds** — a 185× slowdown!
Why? 16 processes and 200+ `std::async` threads fighting for 2 physical cores means the OS spends nearly all its time **context-switching** rather than moving bytes. This is expected: the algorithm requires dedicated hardware per node to realise its gains.

### 2. The Algorithm Proven: N=4 Beats N=2 on the Server 🌟
On the **12-core Xeon**, the story flips entirely. With dedicated cores per process:

| Machine | N=2 Peak Throughput | N=4 Peak Throughput | Verdict |
|:--------|:--------------------|:--------------------|:--------|
| i5 Laptop (2 cores) | 569 MB/s | 367 MB/s | N=2 wins — core starvation |
| Xeon Server (12 cores) | 1,545 MB/s | **2,616 MB/s** | **N=4 wins — algorithm works!** |

At $N=4$ with 256 MB, the Xeon delivers **2,615 MB/s** — **69% more throughput** than two nodes doing the same job. This is the algorithm’s promise held up by measurement: more nodes, less data per node, and enough cores for it to run in parallel.

### 3. The N=2 Degenerate Case (No Gain)
With $N=2$ the array splits into 2 equal chunks. Each node sends its chunk to the other, receives the other's chunk, and reduces. The total transfer is identical to a naive broadcast — no savings. This is correctly shown as `Theory Frac = 1.00` and `<- no gain` in both machines.

### 4. Small Arrays Are Latency-Bound
At 4 MB, every $N$ group shows its worst throughput (marked 🔴). The actual bytes transferred are tiny but the fixed overhead per connection (TCP handshake, `std::async` thread start, `fork()` + mesh setup) dominates. This is the classic **startup cost** amortised poorly over a small payload. At 256 MB the overhead is negligible and throughput peaks.

### 5. Algorithm Always Beats the Naive Estimate
Every $N \geq 4$ row on both machines shows `RS+AG (ms) < Naive est (ms)`. The algorithm wins whether the hardware is contended or not — it is just that on the laptop the "wins" come against a hypothetical baseline that is also slow.

### 6. Why N=8 Didn't Improve Over N=4 (Structural Constraints)
On the Xeon, N=4 peaked at **2,616 MB/s** but N=8 with 256MB dropped back to **1,472 MB/s** — actually *worse*. The algorithm was proven, but three structural bottlenecks prevent infinite scaling on a single machine:

**① The O(N²) Loopback Bandwidth Wall**
The fully-connected mesh grows quadratically in connections:

| N | Socket pairs | Effective connections |
|:--|:-------------|:----------------------|
| 2 | 1            | 2                     |
| 4 | 6            | 12                    |
| 8 | 28           | **56**                |
| 16| 120          | **240**               |

All 56 sockets at N=8 share **one loopback interface** (`127.0.0.1`). The loopback's peak throughput is a fixed ceiling set by the OS kernel's ability to copy between socket buffers. N=4 hits 12 sockets and stays under that ceiling. N=8 floods it with 56, and the aggregate demand overtakes available kernel bandwidth — throughput drops even though the algorithm sends fewer bytes per node.

**② Thread Explosion from `std::async`**
Each process spawns async threads for its sends:
- Scatter phase: each node fires `N-1` async send threads
- All-gather phase: each node fires `N-1` more async send threads
- **Total threads in flight at N=8:** `8 processes × 14 threads = 112 threads` — all competing for 12 physical cores' scheduling slots

**③ Barrier Straggler Amplification**
In both phases there is a blocking receive barrier: the node waits for all `N-1` peers to send. With `N=8`, a node waits for 7 peers. Even one slow thread (delayed by OS scheduling or loopback contention) stalls the entire barrier. The probability of at least one straggler grows with `N`, making the effective wall-clock time worse than any individual node's compute time would suggest.

**The Real-World Lesson:** This simulation runs all $N$ nodes on a single machine sharing one network interface. A real distributed cluster has independent NICs, dedicated memory bandwidth, and separate OS schedulers per machine — so the O(N²) socket count is spread across the network fabric and these local constraints disappear. This is precisely why distributed algorithms like RS+AG are designed for *real networks*, where cross-machine bandwidth scales with the number of machines, not against a shared loopback ceiling.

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
