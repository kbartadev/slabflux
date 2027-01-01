# Blueprint: failover_orchestrator.hpp

**Header:** [`include/slabflux/orchestration/failover_orchestrator.hpp`](../../../include/slabflux/orchestration/failover_orchestrator.hpp)

## 1. Architectural Role
`failover_orchestrator.hpp` implements link-failure detachment and recovery reattachment for `mesh_router` routes in `namespace slabflux::orchestration`. When a link dies or recovers, it updates the router's active route table in O(1) via `sys_events` handlers so business logic stops writing to dead conduits and resumes on newly established conduits.

## 2. Core Components & API Quick-Reference
- **`template<typename RouterType> class failover_orchestrator`** (`namespace slabflux::orchestration`):
  - `explicit failover_orchestrator(RouterType& router)` — Stores a reference to `RouterType`.
  - `void on(slabflux::sys::link_dead_event* ev) noexcept` — Calls `router_.unbind_route(ev->node_id)` to detach the dead conduit in O(1), then calls `trigger_reconnect_logic(ev->node_id)`.
  - `void on(slabflux::sys::link_ready_event* ev) noexcept` — Casts `ev->new_conduit_ptr` to `typename RouterType::conduit_type*` and calls `router_.bind_route(ev->node_id, *new_conduit)` to reattach the route in O(1).
  - `private: void trigger_reconnect_logic(uint16_t node_id)` — Placeholder hook for asynchronous reconnect logic.

## 3. Integration & Constraints
- **Pointer Assumptions**: Both `on(link_dead_event*)` and `on(link_ready_event*)` assume non-null event pointers (null checks are commented out in the hot path) and are marked `noexcept`.
- **Router Interface**: `RouterType` must expose `conduit_type`, `unbind_route(node_id)`, and `bind_route(node_id, conduit_type&)`.
- **Header & Sibling Docs**:
  - [`include/slabflux/orchestration/failover_orchestrator.hpp`](../../../include/slabflux/orchestration/failover_orchestrator.hpp)
  - Sibling doc: [failover_orchestrator.md](failover_orchestrator.md)
