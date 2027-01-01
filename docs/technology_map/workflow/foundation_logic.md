# Foundation: Workflow Logic

**Header:** [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp)

## 1. Theoretical & Hardware Foundation

Deterministic compute-engine hot paths require bounded O(1) execution without dynamic memory allocation, unpredictable branch mispredictions, or non-POD object lifetimes:

- **Compile-Time Concept Dispatch:** Using C++20 `concept` constraints instead of virtual-table dispatch for event handlers (`logic_expert`) enables full inlining and eliminates indirect-branch misprediction penalties on the hot path.
- **Branchless Predication (`CMOV`):** Conditional value selection (`blend`) expresses `condition ? true_val : false_val` in an always-inlined `noexcept` helper so the compiler can lower it to conditional move (`CMOV`) or bit-masking instructions, keeping instruction path length invariant to data volatility.
- **Cache-Line Alignment & Bitmask Indexing:** Aligning fixed-capacity storage (`logic_manifold`) to 64-byte physical cache lines (`alignas(64)`) and indexing via bitwise masking (`idx & (Capacity - 1)` or `idx & 1023`) guarantees O(1) bounded access without modulo division or dynamic bounds exceptions (assuming power-of-two capacity for `logic_manifold`).
- **POD / Trivially Copyable Enforcement:** Requiring `std::is_trivially_copyable_v<T>` on fixed-size containers (`array<T>`) ensures safe, deterministic memory layout without hidden constructors or destructors.

## 2. Grounding in Codebase

Verified in [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp):

- **Namespace:** `slabflux::logic`
- **`logic_expert<T, EventType>` (concept):** Requires `{ expert.on_event(ev, lsn) } noexcept;` for `T& expert`, `const EventType* ev`, and `uint64_t lsn`.
- **`blend<T>(bool condition, T true_val, T false_val) noexcept`:** Annotated with `SLAB_FORCE_INLINE`; returns `condition ? true_val : false_val`.
- **`logic_manifold<T, size_t Capacity>` (struct):** `alignas(64)`, enforces `static_assert((Capacity % 8 == 0), ...)` for SIMD-friendly strides, stores `T elements[Capacity]`, and provides `SLAB_FORCE_INLINE` `operator[]` overloads using `idx & (Capacity - 1)`.
- **`array<T>` (struct):** Fixed-size `T data[1024]` buffer, enforces `static_assert(std::is_trivially_copyable_v<T>, ...)`, and provides `inline T& operator[](size_t idx) noexcept` using `idx & 1023`.
- **`engine` (class):** Base interface for state machines declaring `virtual void step() noexcept = 0;`.

## 3. References

1. **Gamma, E., et al.** (1994). *Design Patterns*. (State and Strategy architectures in zero-alloc systems).
