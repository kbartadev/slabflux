# Foundation: pool.hpp

**Header:** [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)

## 1. Theoretical & Hardware Foundation

High-throughput systems employ different concurrency topologies for memory reclamation (thread-local, SPSC, MPSC, MPMC) depending on producer/consumer cardinality. Defining a C++20 `concept` over the pool interface decouples generic conduits and stage pipelines from the concrete synchronization mechanism while preserving zero-overhead static polymorphism and O(1) allocation, batching, reclamation, and index-based DMA addressing guarantees.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
- **Namespace:** `slabflux::core`
- **Verified Symbols & Invariants:**
  - Aggregates the concrete pool headers: `mpmc_pool.hpp`, `mpsc_pool.hpp`, `mpsc_hybrid_pool.hpp`, `spsc_ring_pool.hpp`, `local_pool.hpp`, and `spsc_pool.hpp`.
  - `template <typename P, typename T> concept MemoryPool` — Requires:
    - Allocation: `p.make_raw()` returning `T*`, and `p.make_batch(batch, count)` convertible to `std::size_t`.
    - Reclamation: `p.release(ptr)` and `p.release_batch(batch, count)` returning `void`.
    - Addressing & Topology: `p.capacity()` convertible to `std::size_t`, and `p.get_raw_ptr_by_id(id)` returning `T*`.
  - `template <typename Event, std::size_t Capacity> using pool = mpmc_pool<Event, Capacity>;` — Default pool alias mapping to `mpmc_pool`.

## 3. References

1. Fraser, Keir. *Practical Lock-Freedom*. University of Cambridge, 2004.
2. Herlihy, Maurice, and Shavit, Nir. *The Art of Multiprocessor Programming*. Morgan Kaufmann, 2008.
