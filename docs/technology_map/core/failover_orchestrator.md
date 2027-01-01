# SlabFlux Core: Failover Orchestrator ([`failover_orchestrator.hpp`](../../../include/slabflux/orchestration/failover_orchestrator.hpp))

## 1. Architectural Overview
Handling network link failures synchronously on the message-sending hot path—or protecting routing tables with mutexes during disconnect and reconnect—stalls traffic across healthy routes and causes tail-latency spikes. `slabflux::orchestration::failover_orchestrator` is a lightweight route-lifecycle handler in the `slabflux::orchestration` namespace that decouples link-state transitions and reconnection orchestration from the hot-path outbound loop. Parameterized on `RouterType` (such as `mesh_router`), it reacts to `slabflux::sys::link_dead_event` and `slabflux::sys::link_ready_event` notifications to call `unbind_route()` on failed routes and `bind_route()` on newly established conduits in O(1) time without blocking business logic.

## 2. Data Structures, Memory Layout & Alignment
- **`template<typename RouterType> class failover_orchestrator`**:
  - `RouterType& router_`: Reference to the mesh router instance whose routing table is updated on link transitions.

## 3. Algorithms, Concurrency & Invariants
- **Link Failure Handling (`on(slabflux::sys::link_dead_event* ev)`)**:
  1. Immediately detaches the failed node from the routing table via `router_.unbind_route(ev->node_id)` so subsequent outbound traffic drops cleanly in O(1) instead of writing to a dead conduit.
  2. Invokes `trigger_reconnect_logic(ev->node_id)` (currently a private stub intended to initiate asynchronous reconnection).
  3. Assumes `ev` is a valid non-null pointer (the null check is intentionally omitted on the hot path).
- **Link Recovery Handling (`on(slabflux::sys::link_ready_event* ev)`)**:
  1. Casts `ev->new_conduit_ptr` to `typename RouterType::conduit_type*` via `reinterpret_cast`.
  2. Reattaches the route via `router_.bind_route(ev->node_id, *new_conduit)` so business logic resumes sending in O(1).
  3. Assumes `ev` and `ev->new_conduit_ptr` are valid non-null pointers.

## 4. Public API & Signatures
- `explicit failover_orchestrator(RouterType& router)`
- `void on(slabflux::sys::link_dead_event* ev) noexcept`
- `void on(slabflux::sys::link_ready_event* ev) noexcept`

## 5. Internal Dependencies
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
- [`slabflux/net/mesh_router.hpp`](../../../include/slabflux/net/mesh_router.hpp)
- [`slabflux/sys/sys_events.hpp`](../../../include/slabflux/sys/sys_events.hpp)
