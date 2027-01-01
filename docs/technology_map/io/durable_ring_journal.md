# SlabFlux IO: Durable Ring Journal ([`slabflux/io/durable_ring_journal.hpp`](../../../include/slabflux/io/durable_ring_journal.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Performing synchronous disk writes (`write`/`fsync`) on a network or compute hot path introduces blocking I/O and unpredictable filesystem latency, while standard mutex-protected queues suffer from lock contention and false sharing between producer and background writer threads.
- **What It Is For & Where It Fits:** `slabflux::io::durable_ring_journal` is a wait-free, cache-line-isolated ring buffer in `slabflux::io` that decouples hot-path `net::wire_frame_lsn<T>` sequencing from asynchronous background persistence (such as `O_DIRECT` disk writes). Upstream hot-path producers append frames via `push()` without blocking, while a background consumer drains committed entries (note: the consumer drain method is not yet implemented in this header).

## 1. Architectural Overview
`slabflux::io::durable_ring_journal` is a lock-free, wait-free ring journal storing `net::wire_frame_lsn<T>` entries for asynchronous persistence (e.g., background `O_DIRECT` disk writes) without blocking the hot path.

- **Execution & Concurrency Model:** Wait-free single-producer `push()` on the hot path using monotonic `head_` sequencing. Cache-line alignment (`alignas(64)`) separates `buffer_`, `head_`, and `tail_` to prevent false sharing between the producer and a background consumer.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename T, size_t Capacity> class durable_ring_journal`
Private fields:
- `alignas(64) net::wire_frame_lsn<T> buffer_[Capacity]` — Fixed-size ring array of LSN-tagged wire frames, aligned to 64 bytes.
- `alignas(64) std::atomic<uint64_t> head_{ 0 }` — Producer write sequence counter, isolated on its own 64-byte cache line.
- `alignas(64) std::atomic<uint64_t> tail_{ 0 }` — Consumer sequence counter, isolated on its own 64-byte cache line.

## 3. Algorithms, Concurrency & Invariants
- **Wait-Free Hot-Path `push(const net::wire_frame_lsn<T>& frame) noexcept`:**
  1. Loads `h = head_.load(std::memory_order_relaxed)`.
  2. Writes `buffer_[h % Capacity] = frame`.
  3. Publishes the entry via `head_.store(h + 1, std::memory_order_release)`.
- **Edge Cases / Current Scope:** `push()` does not check `tail_` for ring-full backpressure (it overwrites `buffer_[h % Capacity]` unconditionally in wait-free fashion). The background `O_DIRECT` consumer drain method is not yet implemented in this header.

## 4. Public API & Signatures
In `namespace slabflux::io`:
```cpp
template<typename T, size_t Capacity>
class durable_ring_journal {
public:
    inline void push(const net::wire_frame_lsn<T>& frame) noexcept;
};
```
- **`push(const net::wire_frame_lsn<T>& frame) noexcept`**: Wait-free append of `frame` into `buffer_[h % Capacity]` followed by a release-store advancing `head_`.

## 5. Internal Dependencies
- [`slabflux/net/wire_frame_lsn.hpp`](../../../include/slabflux/net/wire_frame_lsn.hpp)
