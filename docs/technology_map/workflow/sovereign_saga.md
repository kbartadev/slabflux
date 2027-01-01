# SlabFlux Workflow: Sovereign Saga

> **Header status:** No single `sovereign_saga.hpp` header exists in `include/`. Deterministic saga and workflow primitives are implemented across [`slabflux/workflow/saga.hpp`](../../../include/slabflux/workflow/saga.hpp), [`slabflux/workflow/state_machine.hpp`](../../../include/slabflux/workflow/state_machine.hpp), [`slabflux/dist/durable_saga_orchestrator.hpp`](../../../include/slabflux/dist/durable_saga_orchestrator.hpp), and [`slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp).

## Background & Purpose

- **Why It Exists (The Problem):** Coordinating multi-stage workflows and distributed state transitions with blocking Two-Phase Commit (2PC) protocols, dynamic workflow maps, or heap-allocated command registries stalls hot-path execution on lock/network waits, dynamic memory allocation, and pointer chasing. During crash recovery, reading serialized records into user-space heap objects also incurs redundant kernel-to-user copies and deserialization overhead.
- **What It Is For & Where It Fits:** This document serves as the architectural map connecting SlabFlux's deterministic saga and workflow primitives across four headers: `slabflux/workflow/saga.hpp` (`saga_orchestrator` for compile-time reversible transition chains), `slabflux/workflow/state_machine.hpp` (`deterministic_saga` for fixed-slot `O(1)` workflow state tracking), `slabflux/dist/durable_saga_orchestrator.hpp` (`saga_manager` for zero-copy durable commit/abort marker emission), and `slabflux/core/replay_saga.hpp` (`replay_saga` for `mmap`-backed zero-copy journal replay through `vector_lane_256` and `sf_node_ctx`). Engineers should use this overview to understand how compile-time compensation, bounded state machines, durable markers, and journal replay compose across `slabflux::workflow`, `slabflux::dist`, and `slabflux::core`.

## 1. Architectural Overview
SlabFlux replaces blocking Two-Phase Commit (2PC) protocols and heap-allocated command registries with compile-time, zero-allocation saga orchestration, fixed-capacity state machines, durable commit/abort marker logging, and zero-copy journal replay. Each stage executes deterministically on the hot path with bounded `O(1)` memory and compile-time-resolved compensation.

## 2. Data Structures & Memory Layout
- **Compile-Time Reversible Saga (`slabflux/workflow/saga.hpp`)**:
  - `ReversibleTransition<T, Context>` concept: Requires `{ t.apply(ctx) } -> std::same_as<bool>` and `{ t.revert(ctx) } -> std::same_as<void>`.
  - `saga_orchestrator<Context, Transitions...>`: Stores `std::tuple<Transitions...> transitions_` (static-asserted non-empty), eliminating virtual dispatch and heap allocation.
- **Fixed-Slot Workflow State Machine (`slabflux/workflow/state_machine.hpp`)**:
  - `saga_slot<StateEnum, Payload>`: `StateEnum current_state`, `Payload data`, `bool is_active{false}`.
  - `deterministic_saga<WorkflowDefinition, MaxConcurrentWorkflows = 65536>` (`alignas(64)`): Pre-allocates `std::array<saga_slot<StateEnum, Payload>, MaxConcurrentWorkflows> slots_{}` and holds `const security::semiotic_tapestry* tapestry_{nullptr}`.
- **Durable Saga Marker Manager (`slabflux/dist/durable_saga_orchestrator.hpp`)**:
  - `enum class saga_status : uint8_t { pending, committed, aborted }`.
  - `saga_context` (`alignas(64)`): `uint64_t saga_id`, `saga_status status`, `uint64_t start_time_ns`, `char padding[47]`.
  - `saga_manager<JournalType>`: Holds `JournalType& persistence_`.
- **Journal Replay (`slabflux/core/replay_saga.hpp`)**:
  - `replay_saga<Payload>`: Holds references to `slabflux::compute::vector_lane_256<64>& engine_` and `sf_node_ctx& context_`.

## 3. Algorithms & Invariants
- **Compile-Time Forward/Reverse Unwinding (`saga_orchestrator`)**:
  - `execute(Context& ctx)` calls recursive `apply_step<0>(ctx)`.
  - At step `I`, `std::get<I>(transitions_).apply(ctx)` is evaluated. If it returns `true`, `apply_step<I + 1>(ctx)` runs. If any downstream step returns `false`, `std::get<I>(transitions_).revert(ctx)` is invoked during stack unwinding, compensating prior steps in strict reverse order.
- **Branchless Boundary Fault Dispatch (`deterministic_saga`)**:
  - `on(const Event& ev)` extracts `id = ev->workflow_id`, computes `uint8_t fray = (id >= MaxConcurrentWorkflows) ? 1 : 0`, and dispatches through a 2-entry function-pointer table `aphasic_horizon_[fray]` to either `execute_valid_transition` (`WorkflowDefinition::transition(...)`) or `execute_void_transition` (which records `(fray, ev.workflow_id)` via `tapestry_->engrave_anomaly` if bound).
- **Durable Commit/Abort Markers (`saga_manager`)**:
  - `commit_global_state(saga_id)` and `abort_global_state(saga_id)` issue `std::atomic_thread_fence(std::memory_order_release)`, reserve a zero-copy slot via `persistence_.reserve_slot()`, write `saga_id`, `saga_status::committed` or `saga_status::aborted`, and `__rdtsc()`, then call `persistence_.commit_slot()`.
- **Zero-Copy Replay (`replay_saga`)**:
  - `execute(const char* path, uint64_t target_lsn = 0)` maps the journal via `mmap(..., PROT_READ, MAP_SHARED | MAP_POPULATE, ...)` as `wire_frame_lsn<Payload>[]`, propagates each frame through `engine_.propagate(...)`, advances `context_.commit(frame.lsn)`, and stops early if `target_lsn > 0 && frame.lsn >= target_lsn`.

## 4. Public API & Usage
- `slabflux::workflow::make_saga(ts...)` / `saga_orchestrator::execute(ctx)`: Constructs and executes a compile-time reversible transition chain.
- `slabflux::workflow::deterministic_saga::bind_tapestry(tapestry)` / `on(ev)`: Binds anomaly telemetry and dispatches workflow events in `O(1)`.
- `slabflux::dist::saga_manager::commit_global_state(saga_id)` / `abort_global_state(saga_id)`: Emits durable commit/abort markers.
- `slabflux::core::replay_saga::execute(path, target_lsn = 0)`: Replays a durable journal up to `target_lsn` (or EOF when `0`).

## 5. Linked Headers & Related Docs
- Headers:
  - [`slabflux/workflow/saga.hpp`](../../../include/slabflux/workflow/saga.hpp)
  - [`slabflux/workflow/state_machine.hpp`](../../../include/slabflux/workflow/state_machine.hpp)
  - [`slabflux/dist/durable_saga_orchestrator.hpp`](../../../include/slabflux/dist/durable_saga_orchestrator.hpp)
  - [`slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp)
- Related Docs:
  - [Workflow Index](workflow.index.md)
  - [Saga](saga.md)
  - [State Machine](state_machine.md)
