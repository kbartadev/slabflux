# Foundation: Pinned Allocator SPSC ([`slabflux/core/pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp))

## 1. Theoretical & Hardware Foundation
General-purpose heap allocators (`new`, `malloc`) invoke OS memory management and synchronize global allocator state, introducing unbounded latency spikes on real-time paths. `pinned_allocator_spsc` is a fixed-capacity, SPSC object pool backed by pinned virtual memory and an index-based free ring.

- **Pinned Virtual Memory**: On POSIX systems, the constructor allocates a single contiguous region for the payload array and free-index ring using `::mmap` with `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_LOCKED` (falling back without `MAP_LOCKED` if `mmap` fails) and calls `::mlock` to pin pages in physical RAM and avoid page-fault stalls during hot-path execution. On Windows, it uses `VirtualAlloc(..., MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)`.
- **Shadow-Pointer SPSC Free Ring**: Instead of a CAS-based free list, free slot indices (`uint32_t`) are stored in `free_ring_` with power-of-two `Capacity` (`MASK = Capacity - 1`).
  - Producer (allocator) state (`alloc_head_`, `cached_free_tail_`) and consumer (freer) state (`local_free_tail_`) are isolated on separate `alignas(64)` cache lines, with `shared_free_tail_` (`std::atomic<size_t>`) as the sole shared atomic.
  - `make_raw()` and `make_batch()` read `cached_free_tail_` locally and only perform an `acquire` load of `shared_free_tail_` when local capacity appears exhausted.
  - `free()` / `release_batch()` push freed indices into `free_ring_` and publish `local_free_tail_` via a `release` store to `shared_free_tail_`, amortizing cross-core coherence traffic across batches (`release_batch_no_publish()` + `publish_free_tail()`).

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::pinned_allocator_spsc<T, Capacity>` (`alignas(64)`), enforcing `static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of 2")`.
  - `raw_memory_` (`T*`) and `free_ring_` (`uint32_t*`) carved from a single `total_mmap_bytes_` allocation.
  - Cache-line isolated cursors: `local_free_tail_`, `shared_free_tail_` (`std::atomic<size_t>`), `alloc_head_`, and `cached_free_tail_`.
  - Allocation API: `make_raw()`, `make_batch(T** out_batch, size_t count)`, `is_empty()`.
  - Reclamation API: `free(T* ptr)`, `release(T* ptr)`, `release_batch(T** ptrs, size_t count)`, `release_batch_no_publish(T** ptrs, size_t count)`, `publish_free_tail()`.
  - Indexing & inspection: `get_index(const T*)`, `get_ptr(uint32_t)`, `data()`, `size_bytes()`, `capacity()`, `get_raw_ptr()`, `get_raw_ptr_size()`.

## 3. References
1. **Drepper, U.** (2007). *What Every Programmer Should Know About Memory*. Red Hat, Inc.
2. **Bonwick, J.** (1994). *The Slab Allocator: An Object-Caching Kernel Memory Allocator*. USENIX Summer.
3. **Gorman, M.** (2004). *Understanding the Linux Virtual Memory Manager*. Prentice Hall.
