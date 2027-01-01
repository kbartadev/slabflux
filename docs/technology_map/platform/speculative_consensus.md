# SlabFlux Platform: Speculative Consensus ([`slabflux/platform/speculative_consensus.hpp`](../../../include/slabflux/platform/speculative_consensus.hpp))

## 1. Architectural Overview
Distributed agreement and shared-state critical sections in standard C++ rely on mutexes, spinlocks, or Software Transactional Memory (STM). Mutexes introduce OS scheduler jitter and context switches, spinlocks serialize concurrent readers and writers on a single cache line, and STM adds software instrumentation and log-tracking overhead on every memory access.

`speculative_consensus` (`slabflux::platform`) bypasses STM in favor of Intel TSX Restricted Transactional Memory (`_xbegin`, `_xend`, `_xabort`), allowing the Core to execute consensus critical sections optimistically inside the CPU's L1 cache coherency tracking while global ordering is confirmed in parallel. Combined with an `alignas(64)` atomic fallback lock indicator (`fallback_lock_`) that coordinates optimistic hardware transactions with software fallback writers, `execute_speculatively()` returns `false` whenever a hardware transaction aborts due to contention, capacity overflow, interrupts, or an active fallback writer, enabling the caller or Orchestrator to route execution to a deterministic software fallback path.

## 2. Data Structures, Memory Layout & Alignment
- `class speculative_consensus`
  - `uint64_t last_confirmed_lsn{0};` — Tracks the last confirmed log sequence number (private, initialized to `0`).
  - `alignas(64) std::atomic<uint32_t> fallback_lock_{0};` — Cache-line aligned atomic lock state checked inside hardware transactions to detect active fallback writers and prevent false sharing.

## 3. Algorithms, Concurrency & Invariants
- **Hardware Transactional Execution (`execute_speculatively`)**:
  1. Begins an Intel TSX RTM transaction via `unsigned status = _xbegin();`.
  2. Fast path (`SL_EXPECT_TRUE(status == _XBEGIN_STARTED)`):
     - Checks `fallback_lock_.load(std::memory_order_relaxed) != 0`. If a fallback writer holds the lock, explicitly aborts the hardware transaction with `_xabort(0xFF)` (which rolls back side effects and transfers control to the non-`_XBEGIN_STARTED` abort path).
     - Executes `critical_section()` optimistically under L1 cache conflict tracking.
     - Commits the transaction atomically with `_xend()` and returns `true`.
  3. Abort / Fallback path (`status != _XBEGIN_STARTED`):
     - If the transaction aborts due to capacity overflow, interrupt, conflict, or explicit `_xabort(0xFF)`, returns `false` so the caller/Orchestrator can route execution to a deterministic software fallback path.
- **Memory Ordering**: Uses `std::memory_order_relaxed` on `fallback_lock_` inside the TSX region because hardware transactional memory provides atomicity and isolation; any concurrent write to `fallback_lock_` by a fallback writer triggers a cache-coherency conflict that aborts the TSX transaction.

## 4. Public API & Signatures
- `class speculative_consensus`
  - `template<typename Func> bool execute_speculatively(Func&& critical_section) noexcept`
    - **Parameters**: `critical_section` — callable executed speculatively inside the TSX RTM region.
    - **Returns**: `true` if the hardware transaction committed via `_xend()`; `false` if `_xbegin()` failed or the transaction aborted.
    - **Exception Guarantee**: `noexcept`.

## 5. Internal Dependencies
- [`slabflux/core/snapshot_engine.hpp`](../../../include/slabflux/core/snapshot_engine.hpp)
