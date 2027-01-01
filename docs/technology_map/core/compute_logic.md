# SlabFlux Core: Compute Logic ([`logic.hpp`](../../../include/slabflux/logic/logic.hpp))

> **Header status:** No `compute_logic.hpp` header exists in `include/`. Compile-time `O(1)` logic enforcement and branchless primitives are defined in [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp) under `namespace slabflux::logic`.

## 1. Architectural Overview
Conventional C++ state machines rely on heap-allocated containers, virtual dispatch per event, and data-dependent `if/else` or bounds-check branches, which introduce allocator jitter, inhibit inlining, and trigger branch-misprediction pipeline flushes on hot paths. `logic.hpp` provides the `slabflux::logic` primitives to keep hot-path state machines deterministic, `noexcept`, and free of dynamic heap allocation or virtual dispatch overhead: the `logic_expert` compile-time concept, branchless `blend` selection, and 64-byte cache-line-aligned, bitmask-indexed fixed arrays (`logic_manifold`, `array`). Engineers use these primitives when implementing `noexcept` state-machine handlers and compute kernels that require predictable `O(1)` execution.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename T, size_t Capacity> struct alignas(64) logic_manifold`
64-byte cache-line-aligned fixed array:
- `T elements[Capacity]`: Contiguous storage; enforces `static_assert((Capacity % 8 == 0), "Sovereign Requirement: Capacity must be a multiple of 8 for SIMD.")`.

### `template<typename T> struct array`
Fixed 1024-element POD array:
- `T data[1024]`: Enforces `static_assert(std::is_trivially_copyable_v<T>, "Violation: Type must be POD")`.

### `class engine`
Abstract base interface for state machines requiring `virtual void step() noexcept = 0;`.

## 3. Algorithms, Concurrency & Invariants
- **Static Handler Contract (`concept logic_expert`):**
  - Requires `{ expert.on_event(ev, lsn) } noexcept;` for `(T& expert, const EventType* ev, uint64_t lsn)`, enabling compile-time dispatch without virtual inheritance.
- **Branchless Selection (`blend`):**
  - `condition ? true_val : false_val` lowers to conditional moves (`CMOV`) or bitmasking so instruction path length does not vary with data.
- **Bitwise-Masked Indexing (`logic_manifold::operator[]`, `array::operator[]`):**
  - `logic_manifold` indexes via `elements[idx & (Capacity - 1)]` (intended for power-of-two `Capacity`) and `array` indexes via `data[idx & 1023]`, providing `O(1)` bounds-safe access without branches.

## 4. Public API & Usage

```cpp
namespace slabflux::logic {

template<typename T, typename EventType>
concept logic_expert = requires(T& expert, const EventType* ev, uint64_t lsn) {
    { expert.on_event(ev, lsn) } noexcept;
};

template<typename T>
SLAB_FORCE_INLINE T blend(bool condition, T true_val, T false_val) noexcept;

template<typename T, size_t Capacity>
struct alignas(64) logic_manifold {
    T elements[Capacity];
    SLAB_FORCE_INLINE T& operator[](size_t idx) noexcept;
    SLAB_FORCE_INLINE const T& operator[](size_t idx) const noexcept;
};

template<typename T>
struct array {
    T data[1024];
    inline T& operator[](size_t idx) noexcept;
};

class engine {
public:
    virtual void step() noexcept = 0;
};

} // namespace slabflux::logic
```

## 5. Linked Headers & Related Docs
- **Header**: [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp)
- **Internal Dependencies**: [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), `<type_traits>`, `<immintrin.h>`, `<concepts>`
- **Related Docs**: [blueprint_compute_logic.md](./blueprint_compute_logic.md), [foundation_compute_logic.md](./foundation_compute_logic.md), [core.index.md](./core.index.md)
