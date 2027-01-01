# Foundation: Orchestration & Failover

**Headers:**
- [`include/slabflux/orchestration/distributed_state_matrix.hpp`](../../../include/slabflux/orchestration/distributed_state_matrix.hpp)
- [`include/slabflux/orchestration/failover_orchestrator.hpp`](../../../include/slabflux/orchestration/failover_orchestrator.hpp)

## 1. Theoretical & Hardware Foundation
The `orchestration` subsystem combines cache-aligned state propagation with $O(1)$ route failover:
- **Cache-Aligned State Space & Lock-Free Activity Bitmask:** `state_manifold<Dimensions...>` and `distributed_state_matrix<MaxLanes, MaxDimensions>` lay out dense `float` matrices (`transition_matrix` and `node_states`) with `alignas(64)` to align with 64-byte L1 cache lines. `distributed_state_matrix` tracks active lanes using a single 64-bit atomic bitmask (`std::atomic<uint64_t> active_event_mask`), allowing idle lanes to be skipped without locks:
  - `process_network_event` sets a lane bit with `fetch_or(1ULL, std::memory_order_relaxed)` and triggers `propagate_state<5>()`.
  - `propagate_state<MaxDepth>` loads `active_event_mask` with `std::memory_order_acquire` (returning immediately if `0`), unrolls `MaxDepth` iterations (`#pragma unroll`) calling `compute_simd_transitions` (currently a pass-through stub returning `current_mask`), and clears inactive bits with `fetch_and(mask, std::memory_order_release)`.
- **O(1) Link Failover:** `failover_orchestrator<RouterType>` decouples transport failure/recovery from business-logic packet emission. On `link_dead_event*`, it immediately calls `router_.unbind_route(ev->node_id)` so subsequent sends drop cleanly in $O(1)$ instead of writing to a dead conduit, then invokes `trigger_reconnect_logic(ev->node_id)` (currently a stub). On `link_ready_event*`, it casts `ev->new_conduit_ptr` to `typename RouterType::conduit_type*` and reattaches it via `router_.bind_route(ev->node_id, *new_conduit)`.

## 2. Grounding in Codebase
- **Headers:**
  - [`include/slabflux/orchestration/distributed_state_matrix.hpp`](../../../include/slabflux/orchestration/distributed_state_matrix.hpp)
  - [`include/slabflux/orchestration/failover_orchestrator.hpp`](../../../include/slabflux/orchestration/failover_orchestrator.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::orchestration::state_manifold<Dimensions...>` — `MAX_DIMENSIONS = sizeof...(Dimensions)`, `alignas(64) float transition_matrix[MAX_DIMENSIONS][MAX_DIMENSIONS]`.
  - `slabflux::orchestration::distributed_state_matrix<MaxLanes, MaxDimensions>` — `alignas(64)` struct with `std::atomic<uint64_t> active_event_mask{0}`, `alignas(64) float node_states[MaxLanes][MaxDimensions]`, `process_network_event(std::string_view)`, `propagate_state<MaxDepth = 5>()`, and `compute_simd_transitions(...)`.
  - `slabflux::orchestration::failover_orchestrator<RouterType>` — holds `RouterType& router_`, handles `on(slabflux::sys::link_dead_event* ev) noexcept` (`unbind_route`, `trigger_reconnect_logic`) and `on(slabflux::sys::link_ready_event* ev) noexcept` (`bind_route`).

## 3. References
1. **Veldhuizen, T.** (1995). *Expression Templates*. C++ Report. (Compile-time static composition patterns).
