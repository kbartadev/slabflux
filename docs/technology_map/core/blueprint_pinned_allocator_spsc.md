# Blueprint: pinned_allocator_spsc.hpp

**Header:** [`include/slabflux/core/pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp)

## 1. Architectural Role
Single-Producer Single-Consumer (SPSC) slab allocator in `slabflux::core` using a Shadow Pointer (High-Watermark) pattern. It decouples the allocator thread and freer thread onto separate 64-byte cache lines with a single one-way atomic tail (`shared_free_tail_`), eliminating MESI RFO ping-pong on the hot path.

## 2. Core Components & API Quick-Reference
- **`template<typename T, size_t Capacity> class alignas(64) pinned_allocator_spsc`**
  - `using value_type = T;`, `static constexpr size_t MASK = Capacity - 1;`
  - **Allocation (Producer/Allocator Thread)**:
    - `T* make_raw() noexcept`: Pops from `free_ring_[alloc_head_ & MASK]`; reloads `cached_free_tail_` from `shared_free_tail_` (`memory_order_acquire`) only when `alloc_head_ == cached_free_tail_`.
    - `size_t make_batch(T** out_batch, size_t count) noexcept`: Amortizes the `shared_free_tail_` acquire load across up to `count` slots.
    - `bool is_empty() noexcept`: Refreshes `cached_free_tail_` if equal to `alloc_head_` and returns `alloc_head_ == cached_free_tail_`.
  - **Reclamation (Consumer/Freer Thread)**:
    - `void free(T* ptr) noexcept` / `void release(T* ptr) noexcept`: Appends slot index to `free_ring_[local_free_tail_ & MASK]` and stores `local_free_tail_` to `shared_free_tail_` (`memory_order_release`).
    - `void release_batch(T** ptrs, size_t count) noexcept`: Updates `local_free_tail_` for all `count` pointers and issues a single `shared_free_tail_.store(..., memory_order_release)`.
    - `void release_batch_no_publish(T** ptrs, size_t count) noexcept` + `void publish_free_tail() noexcept`: Deferred-publish batch variant.
  - **Addressing & Telemetry**:
    - `uint32_t get_index(const T* ptr) const noexcept` / `T* get_ptr(uint32_t index) noexcept`
    - `void* data() const noexcept` / `void* get_raw_ptr() noexcept` / `size_t get_raw_ptr_size() const noexcept`
    - `size_t size_bytes() const noexcept` / `size_t capacity() const noexcept`

## 3. Integration & Constraints
- **Capacity & Alignment**: `Capacity` must be a power of two. `local_free_tail_`, `shared_free_tail_`, and `alloc_head_` are each `alignas(64)`.
- **SPSC Contract & Raw Slots**: Strictly 1 allocator thread and 1 freer thread. Returns raw uninitialized storage (`&raw_memory_[index]`) without invoking constructors or destructors.
- **Physical Residency**: Allocates `raw_memory_` + `free_ring_` via `mmap(MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_LOCKED)` (falling back without `MAP_LOCKED`) and calls `::mlock` (or `VirtualAlloc` on Windows). Non-copyable.
- **Header**: [`include/slabflux/core/pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp)
- **Sibling Docs**: [foundation_pinned_allocator_spsc.md](./foundation_pinned_allocator_spsc.md), [pinned_allocator_spsc.md](./pinned_allocator_spsc.md), [blueprint_mpsc_pool.md](./blueprint_mpsc_pool.md)
