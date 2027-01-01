# Foundation: mpsc_pool.hpp

**Header:** [`include/slabflux/core/mpsc_pool.hpp`](../../../include/slabflux/core/mpsc_pool.hpp)

## 1. Theoretical & Hardware Foundation

In single-producer, multi-consumer (SPMC) processing pipelines where worker threads return completed buffers to an ingress producer thread, full MPMC synchronization on the allocation path is unnecessary. An asymmetric pool separates the producer's fast allocation path from cross-thread reclamation:

1. **Producer-Local LIFO Stack:** Allocations (`make_raw`, `make_batch`) pop directly from a non-atomic `lifo_stack_` owned exclusively by the producer thread, requiring zero atomic RMW instructions on the hot path and warming upcoming slots with `__builtin_prefetch`.
2. **Bounded MPSC Sequence-Validated Return Ring:** Any thread may call `release` or `release_batch`. Reclaimers acquire a ticket on `return_push_` via `fetch_add(..., std::memory_order_relaxed)`, wait for the slot's `return_sequences_[idx]` to match `pos` (`std::atomic::wait` in `release`, `_mm_pause()` in `release_batch`), write the pointer into `return_ptrs_[idx]`, and publish `pos + 1` with `memory_order_release` and `notify_one()`.
3. **Amortized Producer Sweep (`reclaim_returns`):** The producer drains up to `MAX_RECLAIM_BURST` (`1024`) returned pointers per sweep back onto `lifo_stack_`, prefetching the next sequence and pointer entries (`_MM_HINT_T0`) and resetting each slot's sequence to `p + Capacity`. Under `reclaim_strategy::automatic`, `make_raw` and `make_batch` trigger `reclaim_returns()` when the LIFO stack runs low.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/mpsc_pool.hpp`](../../../include/slabflux/core/mpsc_pool.hpp)
- **Namespace:** `slabflux::core`
- **Verified Symbols & Invariants:**
  - `enum class reclaim_strategy { manual, automatic };`
  - `template <typename T> concept SlabElementMPSC` — Requires `std::is_destructible_v<T>` and `sizeof(T) > 0`.
  - `template <SlabElementMPSC T, std::size_t Capacity, reclaim_strategy Strategy = reclaim_strategy::manual> class alignas(64) mpsc_pool` — Enforces `(Capacity & (Capacity - 1)) == 0` for `Mask = Capacity - 1`.
  - `storage_node` (`alignas(64)`), `lifo_stack_`, `alignas(64) std::size_t lifo_head_`, `return_sequences_`, `return_ptrs_`, `alignas(64) std::atomic<std::size_t> return_push_`, `alignas(64) std::atomic<std::size_t> return_pop_`, `MAX_RECLAIM_BURST = 1024`.
  - `make_raw(Args&&...)`, `make_batch(T**, size_t)`, `make(Args&&...)`, `get_raw_ptr_by_id(uint32_t)`.
  - `release(T*)`, `release_batch(T**, size_t)`, `release(managed_data<T, mpsc_pool>&)`, `release(scoped_ptr<ValueType>&)`, `reclaim_returns()`, `deleter_fn`, `capacity()`.
  - `asymmetric_pool` — Backward-compatibility template alias for `mpsc_pool`.

## 3. References

1. Vyukov, Dmitry. "Intrusive MPSC node-based queue", 1024cores, 2012.
2. Herlihy, Maurice, and Shavit, Nir. *The Art of Multiprocessor Programming*. Morgan Kaufmann, 2008.
