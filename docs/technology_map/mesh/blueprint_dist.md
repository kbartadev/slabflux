# Blueprint: Distributed Mesh

**Headers:**
- [`include/slabflux/mesh/causal_mesh.hpp`](../../../include/slabflux/mesh/causal_mesh.hpp)
- [`include/slabflux/mesh/causal_ingress_router.hpp`](../../../include/slabflux/mesh/causal_ingress_router.hpp)

## 1. Architectural Role
`slabflux::mesh` defines the zero-copy wire representation (`wire_frame<T>`, `causal_vector`) and ingress routing shell (`causal_ingress_router`) for multi-node causal event delivery into the deterministic compute engine.

## 2. Core Components & API Quick-Reference

### `causal_mesh.hpp` (`namespace slabflux::mesh`)
- **`constexpr size_t MAX_CLUSTER_NODES = 8;`** — Compile-time cluster node bound.
- **`struct alignas(64) causal_vector`:**
  - `uint64_t sequences[MAX_CLUSTER_NODES]{0};`
  - `inline bool operator==(const causal_vector& other) const noexcept` — Element-wise comparison across `MAX_CLUSTER_NODES`.
- **`template<typename T> struct alignas(64) wire_frame`:**
  - `uint16_t origin_node_id;`
  - `uint64_t sequence_id;`
  - `causal_vector causal_state;`
  - `T payload;`

### `causal_ingress_router.hpp` (`namespace slabflux::mesh`)
- **`template <typename EventType, size_t ParkingLotCapacity, typename Engine, typename NetAlloc, typename NackBus, typename NackAlloc> class alignas(64) causal_ingress_router`:**
  - **Constructor:**
    `causal_ingress_router(uint16_t node_id, Engine& engine, NetAlloc& net_pool, NackBus& nack_bus, NackAlloc& nack_pool)`
  - **`SLAB_FORCE_INLINE uint64_t on_raw_frame(mesh::wire_frame<EventType>* frame) noexcept`:**
    If `frame != nullptr`, dispatches `&(frame->payload)` (if `frame->payload` exists, otherwise `reinterpret_cast<const EventType*>(frame)`) to `engine_.process(...)`, recycles the frame via `net_pool_.free(frame)`, and returns the resulting `uint64_t` mask (returns `0` if `frame == nullptr`).
  - **Lifecycle / Control-Plane Stubs:**
    - `SLAB_FORCE_INLINE size_t drain_all_parking_lots(uint64_t /* anomaly_mask */) noexcept` (currently returns `0`)
    - `SLAB_HOT void run_liveness_audit() noexcept` (currently a no-op)
    - `SLAB_COLD void purge_all_parking_lots() noexcept` (currently a no-op)

## 3. Integration & Constraints
- **Alignment & Cluster Bound:** Both `causal_vector` and `wire_frame<T>` are `alignas(64)`. Cluster topology is fixed at `MAX_CLUSTER_NODES = 8`.
- **Pool Ownership:** `on_raw_frame` immediately returns `frame` to `net_pool_.free(frame)` after `engine_.process(...)` completes; `Engine::process` must not retain pointers into `frame`.
- **Current Implementation Scope:** In `causal_ingress_router.hpp`, out-of-order parking-lot buffering and NACK emission are not yet implemented (`drain_all_parking_lots`, `run_liveness_audit`, and `purge_all_parking_lots` are stubs; `on_raw_frame` forwards directly to `engine_.process`).
- **Headers:** [`causal_mesh.hpp`](../../../include/slabflux/mesh/causal_mesh.hpp), [`causal_ingress_router.hpp`](../../../include/slabflux/mesh/causal_ingress_router.hpp)
