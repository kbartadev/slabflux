# SlabFlux Sys: Heartbeat Monitor ([`slabflux/sys/heartbeat_monitor.hpp`](../../../include/slabflux/sys/heartbeat_monitor.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Detecting whether a dedicated, pinned compute thread has stalled—due to an infinite loop, hardware hang, or OS preemption—cannot rely on mutexes, condition variables, or OS health-check syscalls on the compute loop without introducing lock contention, cache-line bouncing, or kernel-transition jitter. Sharing unaligned counters alongside other fields also causes false sharing across cores.
- **What It Is For & Where It Fits:** `heartbeat_monitor` provides a cache-line-isolated (`alignas(64)`), lock-free liveness indicator (`shared_heartbeat`) updated at the end of every compute loop iteration via `pulse_heartbeat()`. Using relaxed atomics (`std::memory_order_relaxed`) and `__rdtsc()`, the compute thread records progress and timestamp with minimal cycle overhead while the platform/supervisor thread polls `shared_heartbeat` from another core to detect stalls. Engineers should place `pulse_heartbeat` at the tail of tight compute loops monitored by an external supervisor thread.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`heartbeat_monitor` provides a minimal, low-overhead physical liveness heartbeat. The COMPUTE thread increments an atomic sequence counter and records the CPU Time Stamp Counter (`__rdtsc()`) at the end of every processing loop, allowing the PLATFORM thread to observe progress and detect hardware or thread stalls without locks or syscalls.

## 2. Data Structures, Memory Layout & Alignment
### `struct alignas(64) shared_heartbeat`
Cache-line-aligned (64-byte) shared state block preventing false sharing with adjacent structures:
- `std::atomic<uint64_t> sequence{0};` — Monotonic loop counter incremented on each pulse.
- `std::atomic<uint64_t> last_tsc{0};` — Raw 64-bit TSC timestamp captured via `__rdtsc()`.

## 3. Algorithms, Concurrency & Invariants
### Relaxed Atomic Pulse
`pulse_heartbeat(shared_heartbeat& hb) noexcept` performs two `std::memory_order_relaxed` operations:
1. `hb.sequence.fetch_add(1, std::memory_order_relaxed);`
2. `hb.last_tsc.store(__rdtsc(), std::memory_order_relaxed);`

Because `sequence` and `last_tsc` use `memory_order_relaxed`, no hardware memory fence is emitted on x86-64 beyond atomic instruction semantics, minimizing hot-path cycle overhead. Observers polling `shared_heartbeat` should tolerate transient skew between `sequence` and `last_tsc` across consecutive reads.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    struct alignas(64) shared_heartbeat {
        std::atomic<uint64_t> sequence{0};
        std::atomic<uint64_t> last_tsc{0};
    };

    inline void pulse_heartbeat(shared_heartbeat& hb) noexcept;
}
```
- `pulse_heartbeat(shared_heartbeat& hb) noexcept` — Increments `hb.sequence` and stores `__rdtsc()` into `hb.last_tsc` with `memory_order_relaxed`.
