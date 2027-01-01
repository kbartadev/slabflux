# Foundation: shm_egress.hpp

**Header:** [`include/slabflux/io/shm_egress.hpp`](../../../include/slabflux/io/shm_egress.hpp)

## 1. Theoretical & Hardware Foundation

- **Amortized SPSC Ring Reservation & Contiguous Fast Path:** Rather than checking ring capacity per item, `shm_egress` pops up to 32 events from the outbound conduit and performs a single `reserve_batch_space(count)` on the shared `spsc_ring_conduit` (reverting any unreserved tail via `tx_conduit_.revert_batch`). When `tail_idx + actual_reserved <= Capacity`, the burst does not wrap around the ring boundary, enabling linear pointer increments (`curr_dst++`) instead of per-slot modular indexing.
- **Software Prefetching & Vectorized Payload Copy:** On the contiguous path, the next source event is prefetched into L1 (`_mm_prefetch(..., _MM_HINT_T0)`). For frame types exposing `payload_length` and `data`, the 64-bit `(connection_id << 32) | payload_length` header is written as a single fused store to avoid store-to-load forwarding (STLF) stalls, and the payload is copied in 64-byte chunks via `_mm512_storeu_si512` / `_mm512_loadu_si512` when `__AVX512F__` is defined (falling back to `std::memcpy`).
- **Consolidated Pool Reclamation & Single Batch Commit:** Source buffers are returned to `mem_pool_` (preferring `release_batch_no_publish` + `publish_free_tail` when available) before `wire->commit_n(actual_reserved)` publishes the entire batch to the remote process.

## 2. Grounding in Codebase

- **Verified Header:** [`include/slabflux/io/shm_egress.hpp`](../../../include/slabflux/io/shm_egress.hpp) (namespace `slabflux::io`)
- **Verified Symbols & Invariants:**
  - `template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType> class alignas(64) shm_egress`:
    - Wraps `bridge::shm_bridge<EventType, Capacity> bridge_` and caches `slabflux::core::spsc_ring_conduit<EventType, Capacity>* wire_`.
    - `poll()` (`SLAB_HOT`):
      - Pops up to 32 pointers via `tx_conduit_.pop_batch(batch, 32)`.
      - Reserves ring slots with `wire->reserve_batch_space(count)` and reverts overflow if `tx_conduit_.revert_batch` is supported.
      - Computes `tail_idx = wire->get_ingress_cursor() & (Capacity - 1)` and branches between the contiguous linear path (`tail_idx + actual_reserved <= Capacity`, using `wire->get_reserved_slot(0)` and pointer increments) and the wrap-around scalar fallback (`wire->get_reserved_slot(i)` + `std::memcpy`).
      - Releases buffers to `mem_pool_` and commits via `wire->commit_n(actual_reserved)`.

## 3. References

1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*. (Prefetching, store-to-load forwarding avoidance, and memory ordering in cross-core communication).
