# Foundation: Domain Hierarchy ([`slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp))

## 1. Theoretical & Hardware Foundation
To keep domain state transitions deterministic and bounded in latency, hot-path compute engines avoid heap allocation, virtual dispatch on per-event handlers, and data-dependent branching:

- **Compile-Time Concept Dispatch**: C++20 `concept` constraints (`logic_expert`) verify the handler signature (`on_event(const EventType*, uint64_t) noexcept`) at compile time, enabling full inlining without vtable indirection.
- **Branchless Selection (`CMOV`)**: Expressing conditional value selection via `blend(condition, true_val, false_val)` encourages the compiler to emit conditional move (`CMOV`) or bitmask instructions, reducing branch misprediction penalties.
- **Cache-Aligned, Bitmask-Indexed Containers**: Fixed-capacity arrays (`logic_manifold` aligned to 64 bytes with `Capacity % 8 == 0`, and `array<T>` for trivially copyable types) use power-of-two bitmasking (`idx & (Capacity - 1)` / `idx & 1023`) for $O(1)$ bounds-safe indexing without division or branches.

## 2. Grounding in Codebase
- [`include/slabflux/logic/logic.hpp`](../../../include/slabflux/logic/logic.hpp):
  - `slabflux::logic::logic_expert<T, EventType>`: C++20 concept requiring `{ expert.on_event(ev, lsn) } noexcept;`.
  - `slabflux::logic::blend<T>(bool condition, T true_val, T false_val) noexcept`: `SLAB_FORCE_INLINE` branch-minimized ternary selection.
  - `slabflux::logic::logic_manifold<T, Capacity>`: `alignas(64)` fixed-capacity array enforcing `static_assert((Capacity % 8 == 0))` and bitmask-wrapped `operator[]` (`idx & (Capacity - 1)`).
  - `slabflux::logic::array<T>`: Fixed 1024-element container enforcing `static_assert(std::is_trivially_copyable_v<T>)` with `idx & 1023` indexing.
  - `slabflux::logic::engine`: Abstract base class declaring `virtual void step() noexcept = 0;`.

## 3. References
1. **Evans, E.** (2003). *Domain-Driven Design*. (Data-only anemic domain models in low-latency systems).
