# Foundation: Logic Manifold ([`slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp))

## 1. Architectural Overview
Standard C++ idioms such as `std::vector`, virtual interface dispatch on per-event handlers, and data-dependent `if/else` branches introduce heap allocation, indirect-call mispredictions, and pipeline flushes that break deterministic O(1) latency guarantees on hot compute paths.

Within `slabflux::logic`, this module enforces compile-time O(1) execution guarantees for SlabFlux's Compute Engine by combining the `logic_expert` C++20 concept (which replaces virtual event dispatch with `noexcept` static polymorphism), `blend()` for branchless `CMOV`/masked value selection, `logic_manifold` and `array` for cache-line-aligned fixed-capacity storage with bitmask indexing, and the `engine` base interface (`step()`). Use these primitives when authoring deterministic state machines or event handlers that must execute in constant time with zero dynamic allocation.

## 2. Data Structures, Memory Layout & Alignment

### `logic_expert` Concept
```cpp
template<typename T, typename EventType>
concept logic_expert = requires(T& expert, const EventType* ev, uint64_t lsn) {
    { expert.on_event(ev, lsn) } noexcept;
};
```
Replaces virtual inheritance for event handlers, enforcing a `noexcept` `on_event(const EventType*, uint64_t)` contract at compile time.

### `logic_manifold` Struct
```cpp
template<typename T, size_t Capacity>
struct alignas(64) logic_manifold
```
- **Compile-Time Constraints:** `static_assert((Capacity % 8 == 0), "Sovereign Requirement: Capacity must be a multiple of 8 for SIMD.");`
- **Alignment:** `alignas(64)` cache-line alignment.
- **Member Fields:** `T elements[Capacity];`

### `array` Struct
```cpp
template<typename T>
struct array
```
- **Compile-Time Constraints:** `static_assert(std::is_trivially_copyable_v<T>, "Violation: Type must be POD");`
- **Member Fields:** `T data[1024];` (fixed 1024-element array, zero dynamic allocation).

### `engine` Class
Abstract base class for state machines:
- `virtual void step() noexcept = 0;` (must be O(1)).

## 3. Algorithms, Concurrency & Invariants
- **Masked Predication (`blend`):** `blend(condition, true_val, false_val)` uses the ternary operator (`condition ? true_val : false_val`) so the compiler lowers selection to `CMOV` or bit-masking, keeping instruction path length invariant to data volatility.
- **O(1) Bitmask Indexing:**
  - `logic_manifold::operator[]` indexes `elements[idx & (Capacity - 1)]` (requires `Capacity` to be a power of two for exact modulo wrap-around).
  - `array::operator[]` indexes `data[idx & 1023]`.

## 4. Public API & Signatures
- `template<typename T, typename EventType> concept logic_expert`
- `template<typename T> SLAB_FORCE_INLINE T blend(bool condition, T true_val, T false_val) noexcept`
- `template<typename T, size_t Capacity> struct alignas(64) logic_manifold`
  - `SLAB_FORCE_INLINE T& operator[](size_t idx) noexcept`
  - `SLAB_FORCE_INLINE const T& operator[](size_t idx) const noexcept`
- `template<typename T> struct array`
  - `inline T& operator[](size_t idx) noexcept`
- `class engine`
  - `virtual void step() noexcept = 0`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
