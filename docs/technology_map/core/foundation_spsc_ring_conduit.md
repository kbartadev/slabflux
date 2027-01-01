# Foundation: spsc_ring_conduit.hpp

**Header:** [`include/slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)

## 1. Theoretical & Hardware Foundation

`spsc_ring_conduit` implements a zero-allocation, cache-line-isolated Single-Producer Single-Consumer ring buffer designed for pointer and trivial-value transfer with explicit zero-copy reservation and batched commit/consume primitives:

- **Per-Cursor Cache-Line Isolation:** The ring array (`ring_[Capacity]`) and all six producer/consumer cursors and atomic gates (`local_ingress_cursor_`, `cached_egress_cursor_`, `physical_ingress_gate_`, `local_egress_cursor_`, `cached_ingress_cursor_`, `physical_egress_gate_`) are individually `alignas(64)`, preventing MESI RFO ping-pong between producer and consumer cores.
- **Acquire/Release Horizon Synchronization & Shadow Caching:** Producers and consumers check local shadow cursors (`cached_egress_cursor_` / `cached_ingress_cursor_`) first, issuing `load(std::memory_order_acquire)` on the peer's atomic gate only when the local shadow indicates full or empty. Publishing via `store(..., std::memory_order_release)` guarantees payload visibility prior to cursor advancement.
- **Amortized Reservation & Vectorized Transfers:** Explicit `reserve()` / `reserve_at()` / `reserve_batch_space()` paired with `commit_push()` / `commit_n()` and `peek_at()` / `consume_n()` amortize atomic release/acquire traffic across bursts. `push_batch`/`pop_batch` and `invalidate_by_ptr` accelerate 8-byte element transfers and scans with AVX-512F or AVX2 intrinsics.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)
- **Primary Template:** `slabflux::core::spsc_ring_conduit<T, RequestedCapacity>` (`alignas(64)`, non-copyable)
  - **Capacity:** `Capacity = std::bit_ceil(RequestedCapacity)`, `MASK = Capacity - 1`.
  - **Standard & Managed API:** `try_push`, `push`, `try_pop`, `pop`, `managed_data<ValueType, Pool>` overloads, `on_raw_frame()`, `attach_fault_reporter()`, `on_conduit_full_drop()`.
  - **Zero-Copy Reserve/Commit & Lookahead API:** `reserve()`, `reserve_at(size_t)`, `reserve_batch_space(size_t)`, `get_reserved_slot(size_t)`, `commit_push()`, `commit_n(size_t)`, `consume()`, `consume_n(size_t)`, `commit_pop()`, `is_data_available()`, `available_to_peek()`, `get_peek_slot(size_t)`, `peek_at(size_t)`, `peek()`.
  - **SIMD Batch & Recovery:** `pop_batch` / `push_batch` use `_mm512_loadu_si512`/`_mm512_storeu_si512` (`__AVX512F__`) or `_mm256_loadu_si256`/`_mm256_storeu_si256` (`__AVX2__`) for 8-byte `T`. `invalidate_by_ptr(T target)` uses `std::bit_cast<int64_t>(target)` with `_mm512_cmpeq_epu64_mask` (AVX-512F) or `_mm256_cmpeq_epi64` (AVX2).
  - **Telemetry:** `occupancy()` and `approx_size()` return `physical_ingress_gate_ - physical_egress_gate_` (`memory_order_relaxed`).

## 3. References

1. Fraser, Keir. "Practical Lock-Freedom", University of Cambridge, 2004.
2. Thompson, Martin, et al. "The LMAX Architecture", LMAX Exchange, 2011.
