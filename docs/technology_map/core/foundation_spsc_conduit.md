# Foundation: spsc_conduit.hpp

**Header:** [`include/slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)

## 1. Theoretical & Hardware Foundation

Single-Producer Single-Consumer (SPSC) lock-free ring buffers achieve wait-free/lock-free progress without Compare-And-Swap (CAS) instructions by exploiting single-writer ownership of each index:

- **Acquire/Release Synchronization:** The producer writes payload slots into the ring and publishes `local_ingress_cursor_` via `physical_ingress_gate_.store(..., std::memory_order_release)`. The consumer loads `physical_ingress_gate_.load(std::memory_order_acquire)` before reading slots, establishing a happens-before edge. Symmetrically, the consumer publishes `physical_egress_gate_` with `memory_order_release` and the producer reads it with `memory_order_acquire`.
- **Shadow Cursor Caching & Cache-Line Isolation:** Both producer state (`local_ingress_cursor_`, `physical_ingress_gate_`, `cached_egress_cursor_`) and consumer state (`local_egress_cursor_`, `physical_egress_gate_`, `cached_ingress_cursor_`) are aligned to `SLAB_L1_CACHE_LINE` (64 bytes) to eliminate MESI false sharing. Local shadow cursors (`cached_egress_cursor_`, `cached_ingress_cursor_`) defer cross-core atomic loads until cached capacity or availability is exhausted.
- **Power-of-Two Masking, Prefetching, & SIMD Batching:** Rounding capacity up with `std::bit_ceil` enables `& Mask` indexing instead of modulo. Hot paths issue `_mm_prefetch(..., _MM_HINT_T0)` for the next slot (and dereferenced pointer payloads on `try_pop`), spin with `_mm_pause()`, and vectorize 8-byte `push_batch`/`pop_batch` and `invalidate_by_ptr` scans using AVX-512F or AVX2 intrinsics.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
- **Concept & Constants:** `ConduitElement<T>` requires `std::is_trivially_copyable_v<T>`; `SLAB_L1_CACHE_LINE = 64`.
- **Primary Template:** `slabflux::core::spsc_conduit<T, RequestedSize>` (`alignas(SLAB_L1_CACHE_LINE)`)
  - **Capacity:** `Size = std::bit_ceil(std::max<size_t>(RequestedSize, 2))`, `Mask = Size - 1`.
  - **Producer/Consumer Operations:** `try_push`, `push`, `try_pop`, `pop`, `peek()`, `consume()`, `revert_batch()`, and `managed_data<value_type_pod, Pool>` overloads; `on_raw_frame()`, `attach_fault_reporter()`, `on_conduit_full_drop()`.
  - **SIMD Batch & Recovery:** `pop_batch` / `push_batch` use `_mm512_loadu_si512`/`_mm512_storeu_si512` (`__AVX512F__`) or `_mm256_loadu_si256`/`_mm256_storeu_si256` (`__AVX2__`) for 8-byte `T`. `invalidate_by_ptr(T target)` uses `std::bit_cast<int64_t>(target)` with `_mm512_cmpeq_epi64_mask` (AVX-512F) or `_mm256_cmpeq_epi64` + `_mm256_blendv_epi8` (AVX2).
  - **Telemetry:** `occupancy()` and `approx_size()` compute `physical_ingress_gate_ - physical_egress_gate_` with `memory_order_relaxed`.

## 3. References

1. Thompson, Martin, et al. "The LMAX Architecture", LMAX Exchange, 2011.
2. Vyukov, Dmitry. "Intrusive MPSC node-based queue", 1024cores, 2012.
