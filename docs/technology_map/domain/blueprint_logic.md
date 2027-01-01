# Blueprint: Domain Logic & O(1) Enforcement

**Header:** [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp)

## 1. Architectural Role
Defines compile-time contracts, branchless predication helpers, and fixed-capacity cache-aligned containers in `slabflux::logic` to enforce O(1), allocation-free execution in domain handlers and state machines.

## 2. Core Components & API Quick-Reference
All symbols reside in `namespace slabflux::logic`:

- `template<typename T, typename EventType> concept logic_expert`:
  - Requires `{ expert.on_event(ev, lsn) } noexcept;` for `T& expert`, `const EventType* ev`, `uint64_t lsn`.
- `template<typename T> SLAB_FORCE_INLINE T blend(bool condition, T true_val, T false_val) noexcept`:
  - Branchless conditional selection (`condition ? true_val : false_val`).
- `template<typename T, size_t Capacity> struct alignas(64) logic_manifold`:
  - Enforces `static_assert((Capacity % 8 == 0))`.
  - Fixed array `T elements[Capacity]` with `operator[](size_t idx)` masking indices via `idx & (Capacity - 1)`.
- `template<typename T> struct array`:
  - Fixed array `T data[1024]`, enforcing `static_assert(std::is_trivially_copyable_v<T>)`.
  - `operator[](size_t idx)` masks indices via `idx & 1023`.
- `class engine`:
  - Abstract state-machine base with `virtual void step() noexcept = 0;`.

## 3. Integration & Constraints
- **Power-of-2 Capacity**: `logic_manifold::operator[]` uses `idx & (Capacity - 1)`, which requires `Capacity` to be a power of 2 (in addition to `% 8 == 0`) for uniform wrap-around masking.
- **Noexcept Contract**: `logic_expert::on_event` and `engine::step` are strictly `noexcept`.
- **Headers & Sibling Docs**: [`logic.hpp`](../../../include/slabflux/logic/logic.hpp), [`foundation_logic.md`](./foundation_logic.md), [`domain.index.md`](./domain.index.md).
