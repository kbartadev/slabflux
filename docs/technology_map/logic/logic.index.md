# SLABFLUX Logic Technology Map: Index

**Why it exists:** The `logic` subsystem enforces compile-time `O(1)` deterministic execution for domain logic, eliminating heap allocation, virtual dispatch on hot paths, and data-dependent branch mispredictions.
**How it fits into SlabFlux:** It sits inside the deterministic Compute Engine, isolating pure `noexcept` event handlers (`logic_expert`), branchless selection (`blend`), and cache-aligned fixed containers (`logic_manifold`, `array`) from I/O boundaries.

## 1. Deterministic Predicates
- [Blueprint: Logic Evaluator](./blueprint_logic.md) — API quick-reference and constraints for `logic_expert`, `blend`, `logic_manifold`, `array`, and `engine` in `slabflux::logic`.
- [Foundation: Logic Evaluator](./foundation_logic.md) — Theoretical and hardware rationale for compile-time concept dispatch, branchless `CMOV` lowering, and cache-aligned fixed containers.

## 2. Components & Additional References
- [Logic Docs](./logic.md) — Detailed architectural specification, memory layout, and signatures for `slabflux/logic/logic.hpp`.
