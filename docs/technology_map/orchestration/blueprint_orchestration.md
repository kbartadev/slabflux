# Blueprint: DAG Orchestration

**Headers:**
- [`include/slabflux/orchestration/distributed_state_matrix.hpp`](../../../include/slabflux/orchestration/distributed_state_matrix.hpp)
- [`include/slabflux/orchestration/failover_orchestrator.hpp`](../../../include/slabflux/orchestration/failover_orchestrator.hpp)

## 1. Architectural Role
The `slabflux::orchestration` headers provide two distinct coordination primitives:
1. `distributed_state_matrix.hpp`: A cache-aligned state space (`state_manifold`) and atomic-bitmask-driven lane/dimension propagation matrix (`distributed_state_matrix`) for multi-step state transitions.
2. `failover_orchestrator.hpp`: An event-driven route-binding manager (`failover_orchestrator`) that detaches dead network conduits and reattaches recovered conduits on a mesh router in `O(1)` time.

## 2. Core Components & API Quick-Reference

### State Propagation (`distributed_state_matrix.hpp`)
- **`template<typename... Dimensions> class state_manifold`**:
  - `static constexpr int MAX_DIMENSIONS = sizeof...(Dimensions)`
  - `alignas(64) float transition_matrix[MAX_DIMENSIONS][MAX_DIMENSIONS] = { 0 }`
- **`template<int MaxLanes, int MaxDimensions> struct alignas(64) distributed_state_matrix`**:
  - `std::atomic<uint64_t> active_event_mask{ 0 }` — Lock-free bitmask tracking active lanes/events.
  - `alignas(64) float node_states[MaxLanes][MaxDimensions] = { 0 }` — L1-aligned state table.
  - `SLAB_FORCE_INLINE void process_network_event(std::string_view payload) noexcept` — Sets bit `1ULL` in `active_event_mask` (`memory_order_relaxed`) and invokes `propagate_state<5>()`.
  - `template<int MaxDepth = 5> SLAB_FORCE_INLINE void propagate_state() noexcept` — Loads `active_event_mask` (`memory_order_acquire`), returns immediately if `0`, runs `MaxDepth` unrolled iterations of `compute_simd_transitions(node_states, mask)`, and clears inactive bits via `active_event_mask.fetch_and(mask, std::memory_order_release)`. (`compute_simd_transitions` is currently a pass-through stub returning `current_mask`.)

### Link Failover (`failover_orchestrator.hpp`)
- **`template<typename RouterType> class failover_orchestrator`**:
  - `explicit failover_orchestrator(RouterType& router)`
  - `void on(slabflux::sys::link_dead_event* ev) noexcept` — Calls `router_.unbind_route(ev->node_id)` and `trigger_reconnect_logic(ev->node_id)`.
  - `void on(slabflux::sys::link_ready_event* ev) noexcept` — Casts `ev->new_conduit_ptr` to `typename RouterType::conduit_type*` and calls `router_.bind_route(ev->node_id, *new_conduit)`.

## 3. Integration & Constraints
- **Null-Pointer Assumption:** `failover_orchestrator::on` intentionally omits null checks on `ev` in the hot path; callers must pass valid event pointers.
- **Stubbed Internals:** Both `distributed_state_matrix::compute_simd_transitions` and `failover_orchestrator::trigger_reconnect_logic` are currently stubs.
- **Alignment:** `state_manifold::transition_matrix`, `distributed_state_matrix`, and `distributed_state_matrix::node_states` are `alignas(64)`.
- **Related Files:**
  - Headers: [`distributed_state_matrix.hpp`](../../../include/slabflux/orchestration/distributed_state_matrix.hpp), [`failover_orchestrator.hpp`](../../../include/slabflux/orchestration/failover_orchestrator.hpp)
  - Sibling & Foundation Docs: [`distributed_state_matrix.md`](distributed_state_matrix.md), [`foundation_orchestration.md`](foundation_orchestration.md), [`orchestration.index.md`](orchestration.index.md)
