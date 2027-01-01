# Blueprint: mpmc_conduit.hpp

**Header:** [`include/slabflux/core/mpmc_conduit.hpp`](../../../include/slabflux/core/mpmc_conduit.hpp)

## 1. Architectural Role
Lock-free, hardware-aligned Multi-Producer Multi-Consumer (MPMC) ring conduit in `slabflux::core`. It shards contention across power-of-two `mpmc_lane` instances with sticky CPU-core routing and detached atomic sequence arrays to avoid L3 interconnect stalls and false sharing.

## 2. Core Components & API Quick-Reference
- **`template <POD T, std::size_t RequestedSize, std::size_t NumLanes = 8> class alignas(64) mpmc_conduit`**
  - `using value_type = T;`, `using value_type_pod = std::remove_pointer_t<T>;`
  - **Capacity Rounding**: Rounds `RequestedSize` up via `std::bit_ceil` (minimum 2, clamped to at least `NumLanes`), with `LaneCapacity = TotalSize / NumLanes`.
  - **Ingress**:
    - `bool try_push(const T& item) noexcept` / `bool push(const T& item) noexcept`
    - `bool try_push(T* item) noexcept` / `bool push(T* item) noexcept` (when `!std::is_pointer_v<T>`)
    - `bool try_push(managed_data<value_type_pod, Pool>&)` / `void push(managed_data<value_type_pod, Pool>&)`
    - `size_t push_batch(const T* in_batch, size_t max_count) noexcept` (CAS-N batch claim + AVX-512 store for 8-byte trivially copyable `T`)
    - `bool on_raw_frame(const T& item, int) noexcept`
  - **Egress**:
    - `bool try_pop(T& out_item) noexcept` / `void pop(T& out_item) noexcept` / `T pop() noexcept`
    - `managed_data<value_type_pod, Pool> try_pop(Pool& pool) noexcept` / `pop(Pool& pool)` (requires `std::is_pointer_v<T>`)
    - `size_t pop_batch(T* out_batch, size_t max_count) noexcept` (CAS-N batch claim + AVX-512 load for 8-byte trivially copyable `T`)
  - **Telemetry, Hooks & Invalidation**:
    - `size_t occupancy() const noexcept` / `size_t approx_size() const noexcept`
    - `void bind_aphasic_horizon(void* ctx, void (*void_fn)(void*, uint8_t)) noexcept` / `void on_conduit_full_drop() noexcept`
    - `void invalidate_by_ptr(T target) noexcept` (AVX-512 / AVX2 / scalar sweep zeroing matching 8-byte bit patterns)

## 3. Integration & Constraints
- **Alignment & Isolation**: Class and each `mpmc_lane` are `alignas(64)`; `sequences_`, `physical_ingress_gate_`, and `physical_egress_gate_` are 64-byte aligned. `NumLanes` must be a power of two.
- **Sticky Routing**: `select_producer_lane` / `select_consumer_lane` cache `hardware_topology::get_current_cpu()` once per thread in `thread_local std::size_t cached_core_idx` and probe neighboring lanes on saturation/emptiness.
- **Physical Residency**: Allocates each lane via `mmap` (`MAP_HUGETLB | MAP_HUGE_2MB`, falling back to `MAP_POPULATE | MAP_LOCKED` then `MAP_PRIVATE | MAP_ANONYMOUS`), `madvise(MADV_HUGEPAGE | MADV_DONTDUMP)`, and `mlock` (or `VirtualAlloc` on Windows). Non-copyable.
- **Header**: [`include/slabflux/core/mpmc_conduit.hpp`](../../../include/slabflux/core/mpmc_conduit.hpp)
- **Sibling Docs**: [foundation_mpmc_conduit.md](./foundation_mpmc_conduit.md), [mpmc_conduit.md](./mpmc_conduit.md), [blueprint_mpmc_sharded_conduit.md](./blueprint_mpmc_sharded_conduit.md), [blueprint_hardware_topology.md](./blueprint_hardware_topology.md)
