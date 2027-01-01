# SLABFLUX Workflow Technology Map: Index

**Why it exists:** Traditional workflow engines rely on blocking Two-Phase Commit (2PC), heap-allocated command objects, virtual dispatch, and dynamic `switch`/`case` state trees, all of which break deterministic $O(1)$ latency bounds. The `workflow` subsystem provides compile-time concept dispatch, zero-allocation reversible sagas, and fixed-capacity state machines.

**How it fits into SlabFlux:** Compute handlers satisfy the `logic_expert` concept and operate over cache-line-aligned `logic_manifold` and `array` containers (`slabflux::logic`). Multi-step operations compose via `saga_orchestrator` (`slabflux::workflow::saga`), while concurrent workflow lifecycles are tracked in $O(1)$ by `deterministic_saga` (`state_machine.hpp`) with branchless fault dispatch and optional `security::semiotic_tapestry` anomaly recording.

## 1. Execution Pipelines
- [Blueprint: Workflow Logic](./blueprint_logic.md) — API quick-reference and constraints for `logic_expert`, branchless `blend`, cache-line-aligned `logic_manifold`, `array`, and `engine`.
- [Foundation: Workflow Logic](./foundation_logic.md) — Hardware and compiler rationale for C++20 concept dispatch, `CMOV` predication, bitmask indexing, and POD enforcement.

## 2. Components & Additional References
- [Sovereign Saga Docs](./sovereign_saga.md) — Cross-subsystem overview of `saga_orchestrator`, `deterministic_saga`, `durable_saga_orchestrator::saga_manager`, and `core::replay_saga`.
- [State Machine Docs](./state_machine.md) — Foundation for `deterministic_saga` (`state_machine.hpp`) using statically allocated `saga_slot` arrays and branchless transition dispatch.

## Additional Components
- [Saga Docs](./saga.md) — Compile-time `saga_orchestrator` and `ReversibleTransition` concept executing forward steps and reverse compensation via `std::tuple` unwinding.
