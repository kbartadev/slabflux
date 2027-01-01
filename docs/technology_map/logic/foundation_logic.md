# Foundation: Core Logic

**Header:** [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp)

## 1. Theoretical & Hardware Foundation

`logic.hpp` defines compile-time contracts and fixed-layout containers that keep domain logic deterministic, branch-predictable, and free of dynamic allocation on the hot path:

- **Compile-Time Concept Dispatch (`logic_expert`):** Replaces virtual dispatch on event handlers with a C++20 `concept` requiring `expert.on_event(ev, lsn)` to be `noexcept`, enabling full inlining at the call site.
- **Branchless Selection (`blend`):** Wraps `condition ? true_val : false_val` in a `SLAB_FORCE_INLINE` helper so compilers can lower simple conditional value selection to `CMOV` or bit-masking without control-flow misprediction penalties.
- **Cache-Aligned Fixed Containers (`logic_manifold`, `array`):**
  - `logic_manifold<T, Capacity>` is `alignas(64)`, enforces `Capacity % 8 == 0` for SIMD-friendly strides, and indexes `elements[idx & (Capacity - 1)]` via bitmasking.
  - `array<T>` stores `1024` `std::is_trivially_copyable_v<T>` elements and indexes `data[idx & 1023]` in O(1) time with zero heap allocation.
- **Abstract Step Interface (`engine`):** Provides a minimal `engine` base class with pure virtual `virtual void step() noexcept = 0;`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::logic`):**
  - `template<typename T, typename EventType> concept logic_expert` — Requires `{ expert.on_event(ev, lsn) } noexcept;`.
  - `template<typename T> SLAB_FORCE_INLINE T blend(bool condition, T true_val, T false_val) noexcept` — Branchless value selection helper.
  - `template<typename T, size_t Capacity> struct alignas(64) logic_manifold` — `static_assert(Capacity % 8 == 0)` and bitmasked `operator[]` (`idx & (Capacity - 1)`).
  - `template<typename T> struct array` — Fixed 1024-element container (`static_assert(std::is_trivially_copyable_v<T>)`) with `idx & 1023` indexing.
  - `class engine` — Base class declaring `virtual void step() noexcept = 0;`.

## 3. References

1. **Fowler, M.** (2005). *Event Sourcing*. (Separating I/O from pure domain logic).
