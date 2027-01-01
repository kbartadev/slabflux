# SlabFlux Core: Slab Allocator & Pool Backing ([`slab_allocator.hpp`](../../../include/slabflux/core/slab_allocator.hpp))

## 1. Architectural Overview
Standard `malloc`/`new` allocators suffer from lock contention, unpredictable latency spikes, heap fragmentation, and ABA hazards when multiple threads allocate and recycle fixed-size objects concurrently on a hot path. In `slabflux::core`, `slab_allocator<T, Capacity>` ([`slab_allocator.hpp`](../../../include/slabflux/core/slab_allocator.hpp)) provides a fixed-capacity, ABA-safe, lock-free MPMC/SHM slab allocator backed by page-aligned `mmap` (`MAP_POPULATE` / `MAP_LOCKED`) memory, using cache-line-padded cells and an intrusive free-list with a 64-bit tagged atomic head (`[32-bit ABA version | 32-bit index]`). Used by fabric and object-lifetime layers with `managed_data` and `scoped_ptr` integration, it delivers deterministic O(1) allocation and deallocation for fixed-size objects without heap fragmentation.

There is no standalone `huge_slab_pool.hpp` or `MAP_HUGE_1GB` pool in `include/slabflux/`. Fixed-size slab allocation is implemented by [`slab_allocator.hpp`](../../../include/slabflux/core/slab_allocator.hpp), while 2 MB hugepage allocation is provided separately by [`hugepage_allocator.hpp`](../../../include/slabflux/core/hugepage_allocator.hpp) and [`sys/hugepage_allocator.hpp`](../../../include/slabflux/sys/hugepage_allocator.hpp).

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename T> struct slab_chunk_layout`**:
  - `static constexpr std::size_t stride = (sizeof(T) + sizeof(uint32_t) + 63) & ~std::size_t(63)`: Rounds `sizeof(T) + sizeof(uint32_t)` up to a 64-byte cache-line multiple so metadata never overlaps user storage.
- **`template <typename T, uint32_t Capacity> class alignas(64) slab_allocator`**:
  - **`struct alignas(64) cell`**:
    - `alignas(alignof(T)) uint8_t storage[sizeof(T)]`
    - `uint32_t next_free_index`
    - `static_assert(sizeof(cell) == slab_chunk_layout<T>::stride)`
  - `cell* raw_memory_{nullptr}`: Base pointer of the `mmap` region.
  - `size_t total_bytes_{0}`: Allocation size rounded up to a 4 KB page boundary.
  - `alignas(64) std::atomic<uint64_t> free_head_{0}`: Packed 64-bit tagged head `[32-bit ABA version | 32-bit free index]`, isolated on its own cache line.
  - `static constexpr uint32_t END_OF_LIST = 0xFFFFFFFF`: Sentinel terminating the free list.

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Pinning:**
  - Rejects `Capacity == 0` via `handle_critical_error`.
  - Rounds `Capacity * sizeof(cell)` up to 4096 bytes and attempts `::mmap` with `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_LOCKED`, falling back to `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE` if `MAP_LOCKED` fails.
  - Links `raw_memory_[0 .. Capacity-1]` into a sequential intrusive free list terminated by `END_OF_LIST` and stores `0` into `free_head_` with `std::memory_order_release`.
  - Destructor releases `raw_memory_` via `::munmap`. Copy construction and copy assignment are deleted.
- **ABA-Safe Allocation (`make_raw`):**
  - Loads `free_head_` with `std::memory_order_acquire`. If `index == END_OF_LIST`, returns `nullptr`.
  - Forms `new_head` by incrementing the upper 32-bit ABA version counter and setting the lower 32 bits to `raw_memory_[index].next_free_index`.
  - Executes `free_head_.compare_exchange_strong(head, new_head, std::memory_order_release, std::memory_order_acquire)` in a loop with capped exponential `_mm_pause()` backoff (`1U << (retries & 3)`).
- **ABA-Safe Deallocation (`free`):**
  - Ignores `nullptr`. Computes `index = static_cast<uint32_t>(reinterpret_cast<cell*>(ptr) - raw_memory_)`.
  - Links `c->next_free_index` to the current head index, increments the 32-bit ABA version, and CAS-swaps `free_head_` with `_mm_pause()` backoff on contention.

## 4. Public API & Usage
- `T* make_raw() noexcept` / `void free(T* ptr) noexcept`
- `void release(T* ptr) noexcept` / `void release(managed_data<T, slab_allocator>& item) noexcept` / `void release(scoped_ptr<T>& item) noexcept`
- `template<typename... Args> T* construct(Args&&... args) noexcept` / `void destroy(T* ptr) noexcept`
- `uint32_t get_index(const T* ptr) const noexcept` / `T* get_by_index(uint32_t id) noexcept`
- `static void deleter_fn(void* ctx, void* raw_ptr) noexcept`

## 5. Linked Headers & Related Docs
- [`include/slabflux/core/slab_allocator.hpp`](../../../include/slabflux/core/slab_allocator.hpp)
- [`include/slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`include/slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- Related: [HugePage Allocator](hugepage_allocator.md)
