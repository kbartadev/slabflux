# Foundation: SPSC Conduit ([`slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp))

## 1. Theoretical & Hardware Foundation
`spsc_conduit` is a bounded, lock-free Single-Producer Single-Consumer ring buffer restricted to trivially copyable types (`ConduitElement`: `std::is_trivially_copyable_v<T>`). Its design targets minimal cache-coherence traffic under MESI:

- **Cache-Line Isolation & Shadow Cursors**: Producer state (`local_ingress_cursor_`, `physical_ingress_gate_`, `cached_egress_cursor_`) and consumer state (`local_egress_cursor_`, `physical_egress_gate_`, `cached_ingress_cursor_`) are separated onto distinct `alignas(SLAB_L1_CACHE_LINE)` (64-byte) boundaries. Each side tests capacity/emptiness against its local shadow cursor first, only issuing an `acquire` load on the peer's published gate when the cached bound is reached.
- **Acquire/Release Synchronization**: Published gates (`physical_ingress_gate_`, `physical_egress_gate_`) use `std::memory_order_acquire` and `std::memory_order_release` to establish happens-before ordering for ring slots without full sequential-consistency fences.
- **Power-of-Two Masking & Prefetching**: `Size = std::bit_ceil(std::max<size_t>(RequestedSize, 2))` and `Mask = Size - 1` replace modulo division with bitwise `&`. `try_push` and `try_pop` issue `_mm_prefetch(..., _MM_HINT_T0)` for the next slot (and target object in pointer mode), while blocking `push`/`pop` spin using `_mm_pause()`.
- **SIMD Batching & Invalidation**: For 8-byte trivial elements (`sizeof(T) == 8`), `push_batch` and `pop_batch` vectorize contiguous copies with AVX-512 (`_mm512_loadu_si512` / `_mm512_storeu_si512`) or AVX2 (`_mm256_loadu_si256` / `_mm256_storeu_si256`), and `invalidate_by_ptr` performs SIMD linear search and zeroing via `_mm512_cmpeq_epi64_mask` (AVX-512) or `_mm256_cmpeq_epi64` + `_mm256_blendv_epi8` (AVX2).

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::ConduitElement` (`std::is_trivially_copyable_v<T>`) and `SLAB_L1_CACHE_LINE = 64`.
  - `slabflux::core::spsc_conduit<T, RequestedSize>`: `Size`, `Mask`, `buffer_[Size]`.
  - Non-blocking & peek API: `try_push`, `try_pop`, `peek`, `consume`, `on_raw_frame`.
  - Blocking & batch API: `push`, `pop`, `push_batch`, `pop_batch`, `revert_batch`.
  - Recovery & telemetry: `invalidate_by_ptr`, `occupancy`, `approx_size`, `attach_fault_reporter`, `on_conduit_full_drop`.

## 3. References
1. **Intel Corporation**. (2023). *Intel 64 and IA-32 Architectures Software Developer’s Manual, Volume 3A: System Programming Guide*. Chapter 11: Memory Cache Control.
2. **Herlihy, M.** (1991). *Wait-free synchronization*. ACM Transactions on Programming Languages and Systems (TOPLAS), 13(1), 124-149.
3. **McKenney, P. E.** (2017). *Is Parallel Programming Hard, And, If So, What Can You Do About It?*. kernel.org.
4. **Lamport, L.** (1977). *Proving the Correctness of Multiprocess Programs*. IEEE Transactions on Software Engineering.
