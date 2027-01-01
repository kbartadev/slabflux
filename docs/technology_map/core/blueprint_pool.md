# Blueprint: pool.hpp

**Header:** [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)

## 1. Architectural Role
`pool.hpp` is the umbrella header and behavioral contract for SlabFlux's pre-allocated, bounded memory pools (`mpmc_pool`, `mpsc_pool`, `mpsc_hybrid_pool`, `spsc_ring_pool`, `local_pool`, `spsc_pool`). It eliminates dynamic heap allocation (`malloc`/`new`) and fragmentation on the execution hot path by providing deterministic O(1) object construction and reclamation.

## 2. Core Components & API Quick-Reference
- **Concept `MemoryPool<P, T>`** (`namespace slabflux::core`):
  - **Allocation**: `p.make_raw() -> T*`, `p.make_batch(T** batch, size_t count) -> convertible_to<std::size_t>`
  - **Reclamation**: `p.release(T* ptr) -> void`, `p.release_batch(T** batch, size_t count) -> void`
  - **Addressing & Topology**: `p.capacity() -> convertible_to<std::size_t>`, `p.get_raw_ptr_by_id(uint32_t id) -> T*`
- **Unified Pool API Contract** (implemented across concrete pool headers):
  - `make_raw(...Args)`: Placement-new into pinned slab memory; returns `T*`.
  - `make(...Args)`: Returns `managed_data<T>` for automated RAII reclamation.
  - `release(T*)` / `release(scoped_ptr<T>&)`: Returns memory via amortized return rings (max 32 per cycle).
- **Default Alias**:
  - `template <typename Event, std::size_t Capacity> using pool = mpmc_pool<Event, Capacity>;`

## 3. Integration & Constraints
- **Wait-Free Determinism**: Allocations are O(1), wait-free, and use dual-step prefetching.
- **Cache-Line Isolation**: All pool implementations use 64-byte alignment to prevent false sharing during concurrent cross-thread returns.
- **Header**: [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
