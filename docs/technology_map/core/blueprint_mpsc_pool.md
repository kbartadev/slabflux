# Blueprint: mpsc_pool.hpp

**Header:** [`include/slabflux/core/mpsc_pool.hpp`](../../../include/slabflux/core/mpsc_pool.hpp)

## 1. Architectural Role
Asymmetric slab allocator in `slabflux::core` pairing a single-producer, thread-local O(1) LIFO allocation stack with a lock-free Multi-Producer Single-Consumer (MPSC) return ring for cross-thread deallocation. Designed for topologies where one producer thread allocates objects that are freed by multiple downstream worker threads.

## 2. Core Components & API Quick-Reference
- **`enum class reclaim_strategy { manual, automatic };`**
- **`template <typename T> concept SlabElementMPSC`**: Requires `std::is_destructible_v<T>` and `sizeof(T) > 0`.
- **`template <SlabElementMPSC T, std::size_t Capacity, reclaim_strategy Strategy = reclaim_strategy::manual> class alignas(64) mpsc_pool`** (also aliased as `asymmetric_pool`)
  - **Producer-Side Allocation**:
    - `template <typename... Args> T* make_raw(Args&&... args) noexcept`: Pops from `lifo_stack_` (sweeping `reclaim_returns()` if `Strategy == reclaim_strategy::automatic` and empty) and placement-news `T`.
    - `template <typename... Args> auto make(Args&&... args) noexcept`: Returns `managed_data<T, mpsc_pool>`.
    - `size_t make_batch(T** out_ptrs, size_t count) noexcept`: Batch-pops from `lifo_stack_`.
  - **Any-Thread Reclamation (MPSC Return Ring)**:
    - `void release(T* ptr) noexcept`: Destructs `T` (if non-trivial) and pushes `ptr` to `return_ptrs_` via `return_push_.fetch_add(1)` and `return_sequences_[idx].wait/notify_one`.
    - `void release_batch(T** ptrs, size_t count) noexcept`: Batch-returns pointers with a single `fetch_add(count)`.
    - `void release(managed_data<T, mpsc_pool>&)` / `void release(scoped_ptr<ValueType>&)`
    - `static void deleter_fn(void* ctx, void* raw_ptr) noexcept`
  - **Producer-Side Sweep & Addressing**:
    - `void reclaim_returns() noexcept`: Drains up to `MAX_RECLAIM_BURST` (1024) entries from the MPSC return ring back onto `lifo_stack_`.
    - `T* get_raw_ptr_by_id(uint32_t id) noexcept` / `std::size_t capacity() const noexcept`

## 3. Integration & Constraints
- **Capacity & Alignment**: `Capacity` must be a power of two. `storage_node`, `lifo_head_`, `return_push_`, and `return_pop_` are 64-byte aligned; `return_sequences_` and `return_ptrs_` are detached arrays.
- **Threading Contract**: `make_raw`, `make`, `make_batch`, and `reclaim_returns` must only be called by the single producer thread; `release` / `release_batch` are thread-safe across multiple releaser threads.
- **Physical Residency**: Allocates via `mmap` (`MAP_HUGETLB | MAP_HUGE_2MB`, falling back to `MAP_POPULATE | MAP_LOCKED` then `MAP_PRIVATE | MAP_ANONYMOUS`) with `madvise(MADV_HUGEPAGE)` (or `VirtualAlloc` on Windows).
- **Header**: [`include/slabflux/core/mpsc_pool.hpp`](../../../include/slabflux/core/mpsc_pool.hpp)
- **Sibling Docs**: [foundation_mpsc_pool.md](./foundation_mpsc_pool.md), [mpsc_pool.md](./mpsc_pool.md), [blueprint_mpmc_pool.md](./blueprint_mpmc_pool.md), [blueprint_pinned_allocator_spsc.md](./blueprint_pinned_allocator_spsc.md)
