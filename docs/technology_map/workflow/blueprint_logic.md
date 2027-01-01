# Blueprint: Workflow Logic

**Header:** [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp)

## 1. Architectural Role
Enforces compile-time $O(1)$ determinism and zero-allocation invariants for `slabflux::logic` compute handlers. It replaces virtual event dispatch with C++20 concept constraints, provides branchless operand selection, and defines fixed-capacity, cache-line-aligned containers with bitmask indexing.

## 2. Core Components & API Quick-Reference

### `logic_expert` Concept
- `template<typename T, typename EventType> concept logic_expert`: Requires `{ expert.on_event(ev, lsn) } noexcept;` for `T& expert`, `const EventType* ev`, `uint64_t lsn`. Enables compile-time dispatch and inlining without virtual tables.

### `blend`
- `template<typename T> SLAB_FORCE_INLINE T blend(bool condition, T true_val, T false_val) noexcept`: Branchless conditional selection (`condition ? true_val : false_val`) intended to lower to `CMOV` or bit-masking.

### `logic_manifold<T, Capacity>`
- `template<typename T, size_t Capacity> struct alignas(64) logic_manifold`:
  - Enforces `static_assert(Capacity % 8 == 0)`.
  - Stores `T elements[Capacity]`.
  - `SLAB_FORCE_INLINE T& operator[](size_t idx) noexcept` and `const` overload: Indexes via `elements[idx & (Capacity - 1)]` for branchless bounds masking.

### `array<T>`
- `template<typename T> struct array`:
  - Enforces `static_assert(std::is_trivially_copyable_v<T>)`.
  - Fixed-size `T data[1024]`.
  - `inline T& operator[](size_t idx) noexcept`: Indexes via `data[idx & 1023]`.

### `engine`
- `class engine`: Abstract state-machine base class exposing `virtual void step() noexcept = 0;`.

## 3. Integration & Constraints
- **Power-of-Two `Capacity` for `logic_manifold`**: While the `static_assert` only checks `Capacity % 8 == 0`, `operator[]` uses `idx & (Capacity - 1)`. `Capacity` must be a power of two (and $\ge 8$) for the bitmask to index all elements cleanly without skipping slots.
- **Alignment & POD**: `logic_manifold` is `alignas(64)`; `array<T>` requires `std::is_trivially_copyable_v<T>`.
- **Headers & Sibling Docs**:
  - Header: [`logic.hpp`](../../../include/slabflux/logic/logic.hpp)
  - Sibling Docs: [Workflow Index](workflow.index.md), [Logic Foundation](foundation_logic.md), [State Machine](state_machine.md), [Saga](saga.md), [Sovereign Saga](sovereign_saga.md)
