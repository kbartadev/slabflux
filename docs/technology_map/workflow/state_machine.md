# Foundation: Deterministic State Machine ([`slabflux/workflow/state_machine.hpp`](../../../include/slabflux/workflow/state_machine.hpp))

## 1. Architectural Overview

Tracking many concurrent multi-stage workflows—such as order lifecycles progressing from Pending to Acked to Filled—with `std::unordered_map`, heap-allocated state objects, `switch`/`case` trees, and `if`/`else` bounds checks introduces dynamic allocation jitter, hash-table cache misses, and branch misprediction penalties on out-of-range workflow IDs. To eliminate these overheads, the `state_machine` module enforces a zero-allocation, transition-table-based deterministic finite automaton (DFA) designed for tracking up to `MaxConcurrentWorkflows` concurrent workflows with bounded memory, `O(1)` lookup, and allocation-free anomaly recording.

At the core of `slabflux::workflow` is `deterministic_saga`, a cache-aligned (`alignas(64)`), fixed-capacity state machine that pre-allocates a flat `std::array<saga_slot<StateEnum, Payload>, MaxConcurrentWorkflows>` (defaulting to `65536` slots). Upstream event producers pass events carrying a `workflow_id` into `on(const Event& ev)`, which indexes the slot array in `O(1)` (`id & (MaxConcurrentWorkflows - 1)`) and dispatches through a 2-entry function-pointer table (`aphasic_horizon_[fray]`) to either `WorkflowDefinition::transition(...)` for valid IDs or `execute_void_transition`, recording out-of-bounds faults via `security::semiotic_tapestry::engrave_anomaly` when a tapestry is bound.

## 2. Hardware Implementation Directives
- **Flat Matrix Layout**: Workflows are tracked in a statically allocated `std::array`. Looking up a workflow's state is an `O(1)` array indexing operation `workflows_[id & MASK]`.
- **2D Transition Jump Tables**: Transitions are defined at compile time. The engine uses the `(CurrentState, EventType)` integer tuple to index a 2D matrix of function pointers, entirely avoiding branch prediction penalties during state mutations.
- **Inline Causal Updates**: Successfully executed transitions return a bitmask that instantly triggers the downstream `engine_pulse` to embed the transition into the persistent `durable_journal`.

## 3. Bibliography & Proofs
1. **Harel, D.** (1987). *Statecharts: A visual formalism for complex systems*. Science of Computer Programming.
2. **Vandevoorde, D., & Josuttis, N. M.** (2002). *C++ Templates*. (Compile-time transition tables).
3. **Fog, Agner**. (2021). *Optimizing subroutines in assembly language*. (Jump tables and instruction cache footprint).

## API & Symbols Reference
- `struct saga_slot`
- `class deterministic_saga`
- `using StateEnum`
- `using Payload`
- `using Pointee`
- `using sink_t`
- `execute_valid_transition()`
- `execute_void_transition()`
- `deterministic_saga()`
- `bind_tapestry()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
