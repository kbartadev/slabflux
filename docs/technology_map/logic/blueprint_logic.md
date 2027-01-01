# Blueprint: Core Logic

**Header:** [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp)

## 1. Architectural Role
`slabflux::logic` provides compile-time `O(1)` deterministic compute primitives, concepts, and cache-aligned fixed-capacity containers. It isolates domain logic dispatch from I/O boundaries and prohibits dynamic allocation or unbounded branching on the hot path.

## 2. Core Components & API Quick-Reference
All symbols live in `namespace slabflux::logic`:

- **`template<typename T, typename EventType> concept logic_expert`:**
  Requires `{ expert.on_event(ev, lsn) } noexcept;` where `expert` is `T&`, `ev` is `const EventType*`, and `lsn` is `uint64_t`.
- **`template<typename T> SLAB_FORCE_INLINE T blend(bool condition, T true_val, T false_val) noexcept`:**
  Branchless conditional selection (`condition ? true_val : false_val`) intended to lower to `CMOV` or bit-masking.
- **`template<typename T, size_t Capacity> struct alignas(64) logic_manifold`:**
  - `static_assert((Capacity % 8 == 0), ...)` — Enforces SIMD-multiple capacity.
  - `T elements[Capacity];`
  - `SLAB_FORCE_INLINE T& operator[](size_t idx) noexcept` and `const` overload — `O(1)` bitmask indexing (`elements[idx & (Capacity - 1)]`).
- **`template<typename T> struct array`:**
  - `static_assert(std::is_trivially_copyable_v<T>, ...)` — Enforces POD/trivially copyable elements.
  - Fixed-size `T data[1024];` with `inline T& operator[](size_t idx) noexcept` returning `data[idx & 1023]`.
- **`class engine`:**
  - Abstract base class with `virtual void step() noexcept = 0;`.

## 3. Integration & Constraints
- **Power-of-2 Indexing:** `logic_manifold::operator[]` uses `idx & (Capacity - 1)`; callers must ensure `Capacity` is a power of 2 (in addition to `Capacity % 8 == 0`) for valid wrap-around indexing.
- **No Dynamic Allocation:** Both `logic_manifold` and `array` are fixed-size value aggregates; `logic_expert` handlers must be `noexcept`.
- **Header:** [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp)
- **Dependencies:** `<type_traits>`, `<immintrin.h>`, `<concepts>`, `slabflux/core/hot_path_alignment.hpp`
