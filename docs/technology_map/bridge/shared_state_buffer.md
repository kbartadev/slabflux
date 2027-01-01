# SlabFlux Bridge: Shared State Buffer ([`slabflux/bridge/shared_state_buffer.hpp`](../../../include/slabflux/bridge/shared_state_buffer.hpp))

## 1. Architectural Overview
Namespace: `slabflux::bridge`

Sharing state arrays between compute lanes and external observers over standard heap allocations (`new` or `std::vector`) risks cross-NUMA memory access penalties, cache-line false sharing, and hardware integer division (`%`) overhead on every ring index computation.

`shared_state_buffer.hpp` addresses this by defining `shared_state_slab<T, LaneCount>`, a 64-byte cache-aligned, NUMA-local state container allocated on the calling CPU's local NUMA node via `numa_alloc_onnode`. It pairs a power-of-two `T states[LaneCount]` array with an atomic `published_lsn` retirement marker and branchless compile-time bitmask indexing (`index_of`) for O(1) slot resolution without hardware division overhead, serving as the zero-copy state bridge between the Core and external Engine observers.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename T, size_t LaneCount> struct alignas(64) shared_state_slab`
- **Compile-Time Constraints:**
  ```cpp
  static_assert((LaneCount & (LaneCount - 1)) == 0,
      "LaneCount must be a power of 2 for masked index computations");
  ```
- **Constants & Fields:**
  - `static constexpr size_t MASK = LaneCount - 1;`
  - `T states[LaneCount];` — Fixed array of state lanes (e.g., AVX-512 computed truth values).
  - `std::atomic<uint64_t> published_lsn{0};` — The last Logical Sequence Number retired to this slab.

## 3. Algorithms, Concurrency & Invariants
- **O(1) Masked Indexing (`index_of`):**
  - Computes `static_cast<size_t>(sequence & MASK)` in `constexpr noexcept` without integer division.
- **NUMA-Local Allocation (`create`):**
  1. Queries the caller's current NUMA node via `numa_node_of_cpu(sched_getcpu())`.
  2. Allocates `sizeof(shared_state_slab)` bytes on that node via `numa_alloc_onnode`.
  3. Placement-constructs `shared_state_slab` at the allocated address (`new (ptr) shared_state_slab()`).
  - Note: `create()` does not check for `nullptr` from `numa_alloc_onnode` and has no paired `destroy()` helper in this header; callers must manage lifetime with `numa_free` if reclaimed.

## 4. Public API & Signatures
```cpp
namespace slabflux::bridge {

template<typename T, size_t LaneCount>
struct alignas(64) shared_state_slab {
    static constexpr size_t MASK = LaneCount - 1;

    T states[LaneCount];
    std::atomic<uint64_t> published_lsn{0};

    [[nodiscard]] static constexpr size_t index_of(uint64_t sequence) noexcept;
    static shared_state_slab* create();
};

} // namespace slabflux::bridge
```
- `index_of(uint64_t sequence) noexcept`: Returns `sequence & MASK`.
- `create()`: Allocates and placement-constructs a `shared_state_slab` on the calling CPU's local NUMA node.
