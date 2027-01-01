# SlabFlux Bridge: Shared State Slab ([`shared_state_buffer.hpp`](../../../include/slabflux/bridge/shared_state_buffer.hpp))

> **Header status:** `shared_state_slab` is defined in [`include/slabflux/bridge/shared_state_buffer.hpp`](../../../include/slabflux/bridge/shared_state_buffer.hpp) under `namespace slabflux::bridge` (there is no `shared_state_slab.hpp`).

## 1. Architectural Overview
Sharing state arrays between compute lanes and external observers over standard heap allocations (`new` or `std::vector`) risks cross-NUMA memory access penalties, cache-line false sharing, and hardware integer division (`%`) overhead on every ring index computation.

`shared_state_slab<T, LaneCount>` (defined in `shared_state_buffer.hpp`) solves this by providing a 64-byte cache-aligned, zero-copy, NUMA-local state container allocated on the calling CPU's local NUMA node via `numa_alloc_onnode`. It pairs a power-of-two `T states[LaneCount]` array with an atomic `published_lsn` retirement marker for lock-free tracking and branchless bitmask indexing (`index_of`), serving as the state bridge between the compute core and external engine observers.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename T, size_t LaneCount> struct alignas(64) shared_state_slab`
64-byte cache-line-aligned container:
- `static constexpr size_t MASK = LaneCount - 1`: Bitmask for `O(1)` ring projection.
- `T states[LaneCount]`: Contiguous array of state entries populated by compute lanes.
- `std::atomic<uint64_t> published_lsn{0}`: Last Logical Sequence Number (LSN) retired to the slab.

## 3. Algorithms, Concurrency & Invariants
- **Power-of-Two Lane Invariant:** Enforced at compile time via `static_assert((LaneCount & (LaneCount - 1)) == 0, "LaneCount must be a power of 2 for masked index computations")`.
- **O(1) Branchless Indexing (`index_of`):** Computes `static_cast<size_t>(sequence & MASK)` in `constexpr` time, eliminating integer division (`%`) on the hot path.
- **NUMA-Pinned Allocation (`create`):** Queries the calling thread's CPU and NUMA node via `sched_getcpu()` and `numa_node_of_cpu()`, allocates `sizeof(shared_state_slab)` on that node using `numa_alloc_onnode()`, and placement-constructs the slab in place.
- **LSN Publication:** `published_lsn` is an `std::atomic<uint64_t>` initialized to `0` for atomic reader/writer coordination.

## 4. Public API & Usage

```cpp
namespace slabflux::bridge {

template<typename T, size_t LaneCount>
struct alignas(64) shared_state_slab {
    static_assert((LaneCount & (LaneCount - 1)) == 0,
                  "LaneCount must be a power of 2 for masked index computations");
    static constexpr size_t MASK = LaneCount - 1;

    T states[LaneCount];
    std::atomic<uint64_t> published_lsn{0};

    [[nodiscard]] static constexpr size_t index_of(uint64_t sequence) noexcept;
    static shared_state_slab* create();
};

} // namespace slabflux::bridge
```

## 5. Linked Headers & Related Docs
- **Header**: [`include/slabflux/bridge/shared_state_buffer.hpp`](../../../include/slabflux/bridge/shared_state_buffer.hpp)
- **Internal Dependencies**: `<numa.h>`, `<sched.h>`, `<atomic>`
- **Related Docs**: [bridge.index.md](./bridge.index.md)
