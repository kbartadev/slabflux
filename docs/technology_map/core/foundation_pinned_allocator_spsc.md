# Foundation: pinned_allocator_spsc.hpp

**Header:** [`include/slabflux/core/pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp)

## 1. Theoretical & Hardware Foundation

In a strict single-producer, single-consumer (SPSC) memory lifecycle—such as a network ingress thread allocating slots and a downstream compute thread freeing them—bidirectional atomic RMW operations are unnecessary. `pinned_allocator_spsc` uses a **Shadow Pointer (High-Watermark)** SPSC free-ring:

1. **One-Way Atomic Flow & Cache-Line Isolation:** The consumer/freer thread owns `local_free_tail_` (`alignas(64)`) and publishes progress strictly one-way to `shared_free_tail_` (`alignas(64) std::atomic<size_t>`) using `memory_order_release`. The producer/allocator thread owns `alloc_head_` (`alignas(64)`) and a non-atomic `cached_free_tail_`, refreshing `cached_free_tail_` via `shared_free_tail_.load(std::memory_order_acquire)` only when `alloc_head_ == cached_free_tail_` (or when a batch request exceeds the cached window). This eliminates RFO cache-line ping-pong on the common path.
2. **Detached Free-Ring & Batch Amortization:** The `T* raw_memory_` payload array is separated from the `uint32_t* free_ring_` index ring (`MASK = Capacity - 1`, power-of-two `Capacity`). `release_batch` updates `local_free_tail_` across the entire batch and performs a single `shared_free_tail_.store(..., std::memory_order_release)`; `release_batch_no_publish` and `publish_free_tail` allow explicit deferred publication.
3. **Physical Residency:** On POSIX, the backing region (`payload_bytes + ring_bytes`) is allocated via `::mmap` with `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_LOCKED` (falling back without `MAP_LOCKED` if denied) and pinned with `::mlock`; on Windows, it uses `VirtualAlloc(..., MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp)
- **Namespace:** `slabflux::core`
- **Verified Symbols & Invariants:**
  - `template<typename T, size_t Capacity> class alignas(64) pinned_allocator_spsc` — Enforces `(Capacity & (Capacity - 1)) == 0`.
  - `raw_memory_`, `free_ring_`, `total_mmap_bytes_` — Detached payload and index ring buffers.
  - `alignas(64) size_t local_free_tail_`, `alignas(64) std::atomic<size_t> shared_free_tail_`, `alignas(64) size_t alloc_head_`, `size_t cached_free_tail_` — Cache-line-isolated producer/consumer state.
  - `make_raw()`, `make_batch(T**, size_t)`, `free(T*)`, `release(T*)`, `release_batch(T**, size_t)`, `release_batch_no_publish(T**, size_t)`, `publish_free_tail()`, `is_empty()`, `get_index(const T*)`, `data()`, `get_ptr(uint32_t)`, `size_bytes()`, `capacity()`, `get_raw_ptr()`, `get_raw_ptr_size()`.

## 3. References

1. Lameter, Christoph. "NUMA (Non-Uniform Memory Access): An Overview", *ACM Queue*, 2004.
2. Herlihy, Maurice, and Shavit, Nir. *The Art of Multiprocessor Programming*. Morgan Kaufmann, 2008.
