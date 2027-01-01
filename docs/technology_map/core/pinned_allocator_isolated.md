# SlabFlux Core: Pinned Allocator Isolated ([`slabflux/core/pinned_allocator_isolated.hpp`](../../../include/slabflux/core/pinned_allocator_isolated.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

In multi-producer multi-consumer (MPMC) object pools, standard heap allocators introduce lock contention and OS jitter, while naive lock-free free-lists are vulnerable to the ABA problem under concurrent push/pop races and suffer Read-For-Ownership (RFO) cache-line stalls when adjacent slots share a 64-byte cache line.

`pinned_slab_allocator<T, Capacity>` is a strictly deterministic, wait-free, ABA-protected (32-bit epoch counter + 32-bit index in `free_head_`), `MAP_LOCKED | MAP_POPULATE` `mmap`-backed MPMC slab allocator with explicit object lifecycle management. Using an Isolated Cell architecture where every `cell` is 64-byte aligned to eliminate false sharing and RFO stalls, it pins its backing pages in physical RAM and integrates with `managed_data` and `scoped_ptr` to provide deterministic O(1) allocation and reclamation across concurrent shared-memory and IPC stages.

## 2. Data Structures, Memory Layout & Alignment
- **`template<typename T, size_t Capacity> class alignas(64) pinned_slab_allocator`**
  - **`struct alignas(64) cell`** (private):
    - `alignas(alignof(T)) uint8_t storage[sizeof(T)];`
    - `uint32_t next_free_index;`
  - Fields:
    - `cell* raw_memory_{nullptr}`: Page-rounded `mmap` slab base.
    - `size_t total_bytes_{0}`: Total mapped byte size, rounded up to a 4096-byte page boundary.
    - `alignas(64) std::atomic<uint64_t> free_head_{0}`: Cache-line-isolated 64-bit tagged head (`[ 32-bit ABA Counter | 32-bit Cell Index ]`).

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Residency**:
  - Validates `Capacity > 0` (otherwise invokes `handle_critical_error("Allocator: Capacity must be > 0")`).
  - Maps `total_bytes_` with `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_LOCKED`; calls `handle_critical_error("Allocator: mmap failed")` on `MAP_FAILED`.
  - Links cells `0 .. Capacity - 1` into an intrusive free list terminated by `0xFFFFFFFF`, then stores `0` to `free_head_` with `std::memory_order_release`.
  - Destructor calls `::munlock` and `::munmap`. Non-copyable.
- **ABA-Safe Wait-Free Allocation (`make_raw`)**:
  - Loads `free_head_` (`std::memory_order_acquire`).
  - Extracts the lower 32-bit index; returns `nullptr` if `index == 0xFFFFFFFF`.
  - Computes `new_head` with `(aba_counter + 1) << 32 | raw_memory_[index].next_free_index` and attempts `compare_exchange_strong(head, new_head, std::memory_order_release, std::memory_order_acquire)`.
  - On contention, backs off with `1U << (retries & 3)` `_mm_pause()` cycles.
- **ABA-Safe Deallocation (`free`)**:
  - Ignores `nullptr`. Re-derives `cell*` from `ptr` (valid because `storage` is at offset 0 of `cell`) and computes `index = static_cast<uint32_t>(c - raw_memory_)`.
  - Links `c->next_free_index` to the current head index and CAS-pushes `((aba_counter + 1) << 32) | index` onto `free_head_` (`release`/`acquire`), with the same `_mm_pause()` backoff.

## 4. Public API & Signatures
- `pinned_slab_allocator()` / `~pinned_slab_allocator()`
- `pinned_slab_allocator(const pinned_slab_allocator&) = delete`
- `pinned_slab_allocator& operator=(const pinned_slab_allocator&) = delete`
- `T* make_raw() noexcept`
- `template<typename... Args> T* construct(Args&&... args) noexcept`
- `void free(T* ptr) noexcept`
- `void release(T* ptr) noexcept`
- `void release(managed_data<T, pinned_slab_allocator>& item) noexcept`
- `void release(scoped_ptr<T>& item) noexcept`
- `void destroy(T* ptr) noexcept` (invokes `ptr->~T()` then `free(ptr)`)
- `static void deleter_fn(void* ctx, void* raw_ptr) noexcept`
- `[[nodiscard]] void* data() const noexcept`
- `[[nodiscard]] size_t capacity() const noexcept`

## 5. Internal Dependencies
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
