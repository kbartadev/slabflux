# Foundation: context_pool.hpp

## 1. Theoretical & Hardware Foundation

> **Note:** No standalone `include/slabflux/core/context_pool.hpp` header exists in the repository. This document grounds the core pooling, layout, backpressure, and sink-binding primitives in the verified `core` headers listed below.

- **Compile-Time Cache-Line Isolation**: Modern x86-64/ARM64 coherent caches operate on 64-byte cache lines (`CACHE_LINE_SIZE`). Placing producer and consumer atomics on distinct 64-byte lines eliminates MESI Read-For-Ownership (RFO) ping-ponging, and `consteval` offset checks enforce those invariants at compile time.
- **Spatial Dispersion for MPSC Queues**: Under many-producer contention, hashing thread IDs across independent 64-byte cache-line rows (`cache_row`) reduces CAS contention on a single head index, while a single consumer drains slots with `memory_order_acquire` loads and zero-CAS `memory_order_release` `nullptr` stores.
- **Cycle-Pegged Token-Bucket Flow Control**: A token-bucket valve (`backpressure_valve`) regulates ingestion using hardware timestamp counter deltas (`current_tsc - last_tsc_`) and fixed-point arithmetic, isolating `tokens_` and `last_tsc_` on separate 64-byte lines.
- **Zero-Overhead Sink Binding**: Static template adapters bind a pipeline reference and event type at compile time and serialize trivially copyable events via direct `std::memcpy`.

## 2. Grounding in Codebase

- **Verified Headers:**
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- **Verified Symbols:**
  - `slabflux::core::layout_verifier` (`enforce_cache_aligned`, `enforce_isolation`, `enforce_offset`), `abs_diff`, and macros `SLAB_ENFORCE_OFFSET`, `SLAB_ENFORCE_CACHE_ALIGNED`, `SLAB_ENFORCE_ISOLATION`.
  - `slabflux::core::asymmetric_dispersion_queue<T, CapacityRows = 256>` with `alignas(CACHE_LINE_SIZE) cache_row`, `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)`, `push(T*)`, `pop()`.
  - `slabflux::core::backpressure_valve<BurstLimit = 4096, RefillRate = 100>` (`alignas(64)`) with `update()`, `refill(uint64_t)`, `try_ingest()`, `is_stalled()`.
  - `slabflux::core::bound_sink<Pipeline, Event>` (`handle(Event&)`, `handle(const Event&)`) and `slabflux::core::trivial_serializer<Event>` (`encode()`, `decode()`).

## 3. References

1. Gamma, Erich, et al. "Design Patterns: Elements of Reusable Object-Oriented Software", Addison-Wesley, 1994 (Context Pattern).
2. Drepper, Ulrich. "What Every Programmer Should Know About Memory", Red Hat, Inc., 2007 (Cache Residency).
