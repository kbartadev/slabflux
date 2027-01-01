# Blueprint: Conduits & Memory Arenas Architecture

**Headers:**
- [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
- [`include/slabflux/core/spsc_pool.hpp`](../../../include/slabflux/core/spsc_pool.hpp)
- [`include/slabflux/core/pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp)
- [`include/slabflux/core/conduit.hpp`](../../../include/slabflux/core/conduit.hpp)
- [`include/slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)

## 1. Architectural Role
The allocator and conduit layer provides lock-free, O(1) memory reclamation and inter-thread transport without OS mutexes or heap churn on the hot path. It defines C++20 concepts (`MemoryPool`, `Conduit`, `ConduitElement`), physically pinned SPSC slab pools (`spsc_pool`, `pinned_allocator_spsc`), and cache-line-isolated SPSC/MPMC ring conduits (`spsc_conduit`, `conduit`).

## 2. Core Components & API Quick-Reference
- **`pool.hpp` (`slabflux::core`)**:
  - `concept MemoryPool<P, T>` — Requires `make_raw() -> T*`, `make_batch(T**, size_t)`, `release(T*)`, `release_batch(T**, size_t)`, `capacity()`, `get_raw_ptr_by_id(uint32_t) -> T*`.
  - `template <typename Event, std::size_t Capacity> using pool = mpmc_pool<Event, Capacity>;`
- **`spsc_pool<T, Capacity>`** (`alignas(64)`, `spsc_pool.hpp`):
  - Allocates a contiguous `storage_node[Capacity]` (`alignas(64)`) slab via `mmap` (`MAP_HUGETLB`, falling back to `MAP_LOCKED` or `MADV_HUGEPAGE` + `mlock`; `VirtualAlloc` on Windows) and tracks free slots in `spsc_conduit<T*, Capacity> free_ring_`.
  - Allocation: `make_raw(Args&&...) -> T*` (skips placement-new for trivially default-constructible `T` with 0 args), `make_batch(T**, size_t) -> size_t`, `make(Args&&...) -> managed_data<T, spsc_pool>`.
  - Reclamation: `release(T*)`, `release_batch(T**, size_t)`, `release(managed_data<T, spsc_pool>&)`, `release(scoped_ptr<ValueType>&)`, `static void deleter_fn(void* ctx, void* raw_ptr)`.
  - Recovery & Addressing: `invalidate(T*)` (calls `free_ring_.invalidate_by_ptr(ptr)`), `get_raw_ptr_by_id(uint32_t)`, `capacity()`, `get_raw_ptr()`, `get_raw_ptr_size()`.
- **`pinned_allocator_spsc<T, Capacity>`** (`alignas(64)`, `pinned_allocator_spsc.hpp`):
  - `Capacity` must be a power of 2 (`MASK = Capacity - 1`). Separates `T* raw_memory_` from `uint32_t* free_ring_` inside a pinned `mmap`/`VirtualAlloc` region.
  - Uses one-way shadow-pointer synchronization (`local_free_tail_` -> `shared_free_tail_` on consumer; `alloc_head_` / `cached_free_tail_` on producer).
  - Allocation: `make_raw() -> T*`, `make_batch(T**, size_t) -> size_t`, `is_empty()`.
  - Reclamation: `free(T*)` / `release(T*)`, `release_batch(T**, size_t)`, `release_batch_no_publish(T**, size_t)`, `publish_free_tail()`.
  - Addressing: `get_index(const T*) -> uint32_t`, `get_ptr(uint32_t) -> T*`, `data()`, `size_bytes()`, `capacity()`, `get_raw_ptr()`, `get_raw_ptr_size()`.
- **`conduit.hpp` (`slabflux::core`)**:
  - `concept Conduit<C, T>` — Requires `push`, `try_push`, `on_raw_frame`, `pop`, `try_pop`, `pop_batch`.
  - `template <typename T, std::size_t Capacity, std::size_t NumLanes = 1> using conduit = mpmc_conduit<T, Capacity, NumLanes>;`
- **`spsc_conduit<ConduitElement T, RequestedSize>`** (`alignas(64)`, `spsc_conduit.hpp`):
  - `ConduitElement<T>` requires `std::is_trivially_copyable_v<T>`. `Size = std::bit_ceil(std::max<size_t>(RequestedSize, 2))`.
  - Ingress: `try_push` (value, `T*`, `managed_data`), `push` (spinning with `_mm_pause()`), `push_batch(const T*, size_t)` (AVX-512/AVX2 for 8-byte PODs), `on_raw_frame(const T&, int)`.
  - Egress: `try_pop`, `pop`, `peek()`, `consume()`, `pop_batch(T*, size_t)`, `revert_batch(const T*, size_t)`.
  - Recovery & Telemetry: `invalidate_by_ptr(T)` (AVX-512/AVX2 scan for 8-byte types), `attach_fault_reporter`, `on_conduit_full_drop`, `occupancy()`, `approx_size()`.

## 3. Integration & Constraints
- **1:1 Threading**: `spsc_pool`, `pinned_allocator_spsc`, and `spsc_conduit` are strictly Single-Producer Single-Consumer; concurrent producers or concurrent consumers cause data corruption.
- **No-Copy**: `pinned_allocator_spsc` explicitly deletes copy construction and assignment.
- **Headers & Related Docs**:
  - Headers: [`pool.hpp`](../../../include/slabflux/core/pool.hpp), [`spsc_pool.hpp`](../../../include/slabflux/core/spsc_pool.hpp), [`pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp), [`conduit.hpp`](../../../include/slabflux/core/conduit.hpp), [`spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
  - Component & Foundation: [`foundation_allocators.md`](foundation_allocators.md), [`blueprint_pool.md`](blueprint_pool.md), [`spsc_pool.hpp`](../../../include/slabflux/core/spsc_pool.hpp), [`blueprint_pinned_allocator_spsc.md`](blueprint_pinned_allocator_spsc.md), [`blueprint_conduit.md`](blueprint_conduit.md), [`blueprint_spsc_conduit.md`](blueprint_spsc_conduit.md)
