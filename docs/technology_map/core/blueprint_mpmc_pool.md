# Blueprint: mpmc_pool.hpp

**Header:** [`include/slabflux/core/mpmc_pool.hpp`](../../../include/slabflux/core/mpmc_pool.hpp)

## 1. Architectural Role
Wait-free, fixed-capacity Multi-Producer Multi-Consumer (MPMC) slab allocator in `slabflux::core`. It shards free-lists across power-of-two lanes using 64-bit epoch-tagged heads to eliminate ABA hazards and reduce cross-core L3 cache contention.

## 2. Core Components & API Quick-Reference
- **`template <typename T> concept SlabElementMPMC`**: Requires `std::is_destructible_v<T>` and `sizeof(T) > 0`.
- **`template <SlabElementMPMC T, std::size_t Capacity, std::size_t NumLanes = 8> class alignas(64) mpmc_pool`**
  - `using value_type = T;`, `using value_type_pod = std::remove_pointer_t<T>;`
  - **`struct epoch_nexus`**: Packs/unpacks 32-bit slot index and 32-bit ABA epoch into `uint64_t` (`pack`, `unpack_index`, `unpack_epoch`).
  - **Allocation**:
    - `template <typename... Args> T* make_raw(Args&&... args) noexcept`: Pops a slot from a sharded free-list via CAS and placement-news `T`.
    - `template <typename... Args> auto make(Args&&... args) noexcept`: Returns `managed_data<T, mpmc_pool>`.
    - `size_t make_batch(T** out_ptrs, size_t count) noexcept`: Batch-pops up to `count` slots in a single CAS (default-constructs non-trivially constructible `T`).
  - **Reclamation**:
    - `void release(T* ptr) noexcept` / `void release(managed_data<T, mpmc_pool>&)` / `void release(scoped_ptr<value_type_pod>&)`
    - `void release_batch(T** ptrs, size_t count) noexcept`: Destructs and links batch nodes, then prepends to the local shard head with one CAS.
    - `static void static_deleter(void* ctx, void* raw_ptr) noexcept` / `static void deleter_fn(void* ctx, void* raw_ptr) noexcept`
  - **Addressing & Telemetry**:
    - `uint32_t get_index(const T* ptr) const noexcept` / `T* get_by_index(uint32_t idx) noexcept` / `T* get_raw_ptr_by_id(uint32_t id) noexcept`
    - `void* get_raw_ptr() noexcept` / `size_t get_raw_ptr_size() const noexcept` / `std::size_t capacity() const noexcept`

## 3. Integration & Constraints
- **Alignment & Sharding**: `NumLanes` must be a power of two; each `shard::head` and `payload_node` is `alignas(64)`. Nodes are partitioned evenly (`Capacity / NumLanes`) at construction.
- **Sticky Routing**: `select_lane(offset)` caches `hardware_topology::get_current_cpu()` once per thread in `thread_local std::size_t cached_core_idx`.
- **Physical Residency**: `pool_size_bytes_` is rounded up to 2 MB (`2 * 1024 * 1024`) and allocated via `mmap` (`MAP_HUGETLB | MAP_HUGE_2MB`, falling back to `MAP_POPULATE | MAP_LOCKED` then `MAP_PRIVATE | MAP_ANONYMOUS`), `madvise(MADV_HUGEPAGE | MADV_DONTDUMP)`, and `mlock`. Non-copyable and non-move-assignable.
- **Header**: [`include/slabflux/core/mpmc_pool.hpp`](../../../include/slabflux/core/mpmc_pool.hpp)
- **Sibling Docs**: [foundation_mpmc_pool.md](./foundation_mpmc_pool.md), [mpmc_pool.md](./mpmc_pool.md), [blueprint_mpsc_pool.md](./blueprint_mpsc_pool.md), [blueprint_scoped_ptr.md](./blueprint_scoped_ptr.md)
