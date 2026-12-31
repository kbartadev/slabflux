# SlabFlux Runtime Engine Tutorials

Welcome to the SlabFlux tutorial hub — a hands-on, silicon-first guide to building deterministic, zero-allocation C++20 pipelines. Every number below comes from real, verified runs on an **AMD Ryzen 5 9600X (Zen 5, 6 physical cores, SMT off, GCC 14.2.0)** — backed by raw JSON artifacts in [`benchmarks/results/2026-12-31/`](../../benchmarks/results/2026-12-31/).

---

## Why This Matters (Real Measured Milestones)

By the time you work through these tracks, you will understand how SlabFlux achieves:

| Subsystem | Verified Result (Zen 5) | Why It's Exciting |
| :--- | :--- | :--- |
| **Cross-Core SPSC (`spsc_ring_conduit`)** | **69.7 ns RTT** (~34.9 ns one-way), **532–573M/s** | Two pinned cores exchanging messages in ~190 cycles round-trip |
| **Batch-64 SPSC Burst (`spsc_conduit`)** | **3.51–3.67G/s** | Billions of messages/sec without a single mutex or heap call |
| **Sharded MPMC Pool (8T)** | **661.9M/s** vs **7.80M/s** single-lane | Watching cache-line sharding eliminate MESI contention collapse |
| **100-Stage Static Dispatch (`event_stack`)** | **18.2 ns** vs **114 ns** virtual (~6.3×) | Replacing 100 indirect calls with one fused instruction stream |
| **AES-128-GCM (`aes_gcm_hardware.hpp`)** | **18.77 GiB/s** (**20.16 GB/s**, **14.1×** speedup) | Pure header-only 4-ZMM VAES+VPCLMULQDQ, zero OpenSSL, tag verified |
| **HTTP/1.1 DFA (`baremetal_parser.hpp`)** | **35.6 ns** (**28.1M req/s**) | Zero-copy state-machine parsing in-memory |
| **Deterministic Math (`fast_div`)** | **3.9× faster** than runtime `idiv` | Exact constant-time reciprocal division across all `uint32_t` |

---

## 30-Second Quickstart (Verify It Yourself)

Run the standalone hot-path verification suite (NIST SHA-256 KAT, RFC 4231 HMAC, AES-128-GCM forged-tag rejection, 32 KiB `string_service`, 500K FIFO `spsc_ring_conduit`, 4-thread `mpmc_sharded_conduit`, `fast_div`, and `sigmoid`) under **AddressSanitizer + UndefinedBehaviorSanitizer**:

```bash
g++ -std=c++20 -O2 -g -march=native -fsanitize=address,undefined -fno-omit-frame-pointer \
    -Iinclude tests/core/verify_hot_path.cpp -lpthread -o verify_hot_path
./verify_hot_path
```

Swap `-fsanitize=address,undefined` for `-fsanitize=thread` to prove **zero data races** across the cross-thread lock-free queues.

---

## Pick Your Challenge Path

- **Warmup (15 min) — Beat Virtual Dispatch & Mutexes:**  
  Start with [`tut.1.1.memory_leasing.md`](./tut.1.1.memory_leasing.md) and [`tut.1.2.deterministic_dispatch.md`](./tut.1.2.deterministic_dispatch.md). Build a zero-allocation pool + static pipeline and measure it against a `std::vector<Base*>` baseline.
- **Hot Path (30 min) — Break 500M msg/s Cross-Core:**  
  Read [`tut.1.7.lockfree_conduit_topologies.md`](./tut.1.7.lockfree_conduit_topologies.md) and [`tut.4.4.numa_affinity_laws.md`](./tut.4.4.numa_affinity_laws.md), then run `benchmarks/spsc_hft_bench.cpp` to see `_mm_pause()` and core pinning drop RTT to **69.7 ns**.
- **Silicon Mastery — SIMD, Crypto & Durability:**  
  Dive into [`tut.3.1.vector_lanes.md`](./tut.3.1.vector_lanes.md), [`tut.5.2.durable_journaling.md`](./tut.5.2.durable_journaling.md), and [`tut.8.5.sub_nanosecond_timekeeping.md`](./tut.8.5.sub_nanosecond_timekeeping.md). Inspect [`include/slabflux/security/aes_gcm_hardware.hpp`](../../include/slabflux/security/aes_gcm_hardware.hpp) to see how 4-ZMM VAES+VPCLMULQDQ achieves **18.77 GiB/s**.

---

## Directory Structure

*   **`tut.index.md`**  
    Full track-by-track index across all 48 tutorial files.

*   **`master_curriculum.md`**  
    The syllabus mapping `slabflux/` subsystems to tutorial categories and foundational architecture.

*   **`learning_path.md`**  
    A sequential guide broken down into Beginner, Intermediate, Advanced, and Expert stages, complete with milestones.

*   **`tut.*.md`**  
    Individual tutorial modules covering specific subsystems:
    *   `1.x`: Core Memory & Routing Mechanics
    *   `2.x`: Runtime Environment & Orchestration
    *   `3.x`: Vectorized Compute & AI
    *   `4.x`: Hardware Isomorphism & Telemetry
    *   `5.x`: I/O, Transport, & Networking
    *   `6.x`: Supplemental Resilience
    *   `7.x`: Advanced Gateway & Domain Computing
    *   `8.x`: Timeline Management & String Mechanics

*   **`exercises_solutions.md`**  
    Practical C++20 solutions demonstrating how to compose multiple SlabFlux subsystems (like `mpmc_conduit`, `round_robin_switch`, and `spsc_pool`).

> **Note:** Four tutorials (`tut.2.1`, `tut.4.2`, `tut.6.1`, `tut.7.2`) include status banners because they reference legacy headers not currently present in `include/`.
