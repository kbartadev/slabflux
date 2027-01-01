# SlabFlux SYS: LSN Heartbeat ([`slabflux/sys/lsn_heartbeat.hpp`](../../../include/slabflux/sys/lsn_heartbeat.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Exposing engine progress across threads with mutexes introduces lock contention and scheduler jitter, while unaligned shared atomics suffer false sharing and naive multi-field updates allow observers to read a new LSN paired with a stale state hash or timestamp.
- **What It Is For & Where It Fits:** Provides a 64-byte cache-line-aligned (`alignas(64)`) lock-free publication block (`lsn_heartbeat`) updated via `publish_progress()`. The Compute Engine writes `current_lsn`, `state_hash`, and `__rdtsc()` with a final release store on `last_tsc`, enabling out-of-band supervisors and replication/failover monitors to observe a consistent progress snapshot without blocking the hot path.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`lsn_heartbeat.hpp` provides a cache-line-aligned, lock-free progress publication structure (`lsn_heartbeat`) and helper (`publish_progress`). The Compute Engine updates it after every successful state transition to expose the latest Log Sequence Number (LSN), state hash, and hardware timestamp counter (`__rdtsc()`).

## 2. Dependencies
- Standard/Intrinsic headers: `<atomic>`, `<x86intrin.h>`
- Internal dependencies: None

## 3. Data Structures & Memory Layout

### `slabflux::sys::lsn_heartbeat`
```cpp
struct alignas(64) lsn_heartbeat {
    std::atomic<uint64_t> current_lsn{0};
    std::atomic<uint64_t> state_hash{0};
    std::atomic<uint64_t> last_tsc{0};
};
```
- **Alignment:** `alignas(64)` (64-byte cache-line aligned, isolating the heartbeat block from adjacent structures).
- **Members:**
  - `current_lsn`: Latest published Log Sequence Number, zero-initialized.
  - `state_hash`: Hash of the state at `current_lsn`, zero-initialized.
  - `last_tsc`: Hardware TSC reading captured at publication time, zero-initialized.
- **Size:** Three `std::atomic<uint64_t>` members (24 bytes on 64-bit targets) padded to 64 bytes by `alignas(64)`.

## 4. Public API & Signatures

### `publish_progress`
```cpp
inline void publish_progress(lsn_heartbeat& hb, uint64_t lsn, uint64_t hash) noexcept
```
- Atomically publishes `lsn`, `hash`, and the current `__rdtsc()` timestamp into `hb`.

## 5. Memory Ordering & Synchronization
`publish_progress` executes the following sequence:
1. `hb.current_lsn.store(lsn, std::memory_order_relaxed);`
2. `hb.state_hash.store(hash, std::memory_order_relaxed);`
3. `hb.last_tsc.store(__rdtsc(), std::memory_order_release);`

The final `std::memory_order_release` store to `last_tsc` establishes a happens-before relationship with any observer performing a `std::memory_order_acquire` load on `last_tsc`, ensuring that `current_lsn` and `state_hash` writes are visible once the new `last_tsc` is observed.
