# Foundation: shm_ingress.hpp

**Header:** [`include/slabflux/io/shm_ingress.hpp`](../../../include/slabflux/io/shm_ingress.hpp)

## 1. Theoretical & Hardware Foundation

- **Zero-Syscall Shared-Memory Polling:** `shm_ingress` consumes events from a cross-process `spsc_ring_conduit` mapped via `shm_bridge`, avoiding kernel transitions on the ingress hot path. Each `poll()` queries `available_to_peek()` once and caps the burst at 32 events.
- **Contiguous Linear Path vs. Wrap-Around Fallback:** By masking `wire->get_egress_cursor() & (Capacity - 1)`, `shm_ingress` detects whether `head_idx + burst_count <= Capacity`. On the non-wrapping path, it reads `wire->get_peek_slot(0)` and either dispatches the entire contiguous span via `logic_.on_vector_batch(curr_ev, burst_count)` (if supported) or iterates with linear pointer arithmetic (`curr_ev++`) and L1 prefetching (`_mm_prefetch(curr_ev + 3, _MM_HINT_T0)`). Wrapping bursts fall back to per-slot `wire->get_peek_slot(i)`.
- **Amortized Consumer Cursor Publication:** Regardless of whether items were accepted or dropped (`full_drop_count_`), the entire burst is released to the remote producer with a single `wire->consume_n(burst_count)` call at the end of `poll()`.

## 2. Grounding in Codebase

- **Verified Header:** [`include/slabflux/io/shm_ingress.hpp`](../../../include/slabflux/io/shm_ingress.hpp) (namespace `slabflux::io`)
- **Verified Symbols & Invariants:**
  - `template <typename EventType, size_t Capacity, typename PipelineLogic> class alignas(64) shm_ingress`:
    - Wraps `bridge::shm_bridge<EventType, Capacity> bridge_`, `PipelineLogic& logic_`, cached `wire_`, and `alignas(64) uint64_t full_drop_count_{0}`.
    - `poll()` (`SLAB_HOT`):
      - Reads `available = wire->available_to_peek()`, sets `burst_count = (available < 32) ? available : 32`.
      - Checks `head_idx + burst_count <= Capacity` (`head_idx = wire->get_egress_cursor() & (Capacity - 1)`).
      - Linear path: calls `logic_.on_vector_batch(curr_ev, burst_count)` if detected via `if constexpr (requires ...)`, otherwise unrolls up to 32 iterations calling `logic_.on_raw_frame(*curr_ev, len)` (where `len` is `curr_ev->payload_length + 8` if `payload_length` exists, else `sizeof(EventType)`).
      - Wrap path: calls `logic_.on_raw_frame(*ev, len)` for `wire->get_peek_slot(i)`.
      - Advances consumer cursor once via `wire->consume_n(burst_count)`.

## 3. References

1. **Herlihy, M.** (1991). *Wait-free synchronization*. (Polling mechanics on shared atomic references).
