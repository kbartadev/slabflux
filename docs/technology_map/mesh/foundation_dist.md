# Foundation: Distributed Mesh

## 1. Theoretical & Hardware Foundation

The SlabFlux distributed mesh headers define the wire-format causal metadata and the ingress routing shell for cluster-wide event replication:

- **Fixed-Topology Vector Clocks (`causal_vector`):** `MAX_CLUSTER_NODES` is fixed at compile time to `8`. `causal_vector` is `alignas(64)` (64 bytes, fitting in a single cache line: `8 * sizeof(uint64_t)`) and stores the highest sequence number observed from each node alongside an element-wise `operator==`.
- **Zero-Copy Wire Frame (`wire_frame<T>`):** `wire_frame<T>` is `alignas(64)` and packs `origin_node_id` (`uint16_t`), `sequence_id` (`uint64_t`), `causal_state` (`causal_vector`), and domain `payload` (`T`) directly for NIC DMA without serialization.
- **Ingress Routing & Pool Recycling (`causal_ingress_router`):** `causal_ingress_router` is `alignas(64)` and binds a `node_id_` to `Engine&`, `NetAlloc&`, `NackBus&`, and `NackAlloc&`. In the current implementation, `on_raw_frame(mesh::wire_frame<EventType>* frame)` forwards `&(frame->payload)` (via `requires { frame->payload; }`, or a fallback cast to `const EventType*`) directly to `engine_.process(...)`, immediately recycles `frame` via `net_pool_.free(frame)`, and returns the resulting `uint64_t` mask. The parking-lot and audit methods (`drain_all_parking_lots`, `run_liveness_audit`, `purge_all_parking_lots`) are currently no-op placeholders in the header.

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/mesh/causal_mesh.hpp`](../../../include/slabflux/mesh/causal_mesh.hpp)
  - [`include/slabflux/mesh/causal_ingress_router.hpp`](../../../include/slabflux/mesh/causal_ingress_router.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::mesh`):**
  - `constexpr size_t MAX_CLUSTER_NODES = 8` — Compile-time cluster node bound (`causal_mesh.hpp`).
  - `struct alignas(64) causal_vector` — `uint64_t sequences[MAX_CLUSTER_NODES]{0}` and `operator==` (`causal_mesh.hpp`).
  - `template<typename T> struct alignas(64) wire_frame` — `origin_node_id`, `sequence_id`, `causal_state`, `payload` (`causal_mesh.hpp`).
  - `template <typename EventType, size_t ParkingLotCapacity, typename Engine, typename NetAlloc, typename NackBus, typename NackAlloc> class alignas(64) causal_ingress_router` — `on_raw_frame` (dispatches to `engine_.process` and frees via `net_pool_.free`), plus stubbed `drain_all_parking_lots`, `run_liveness_audit`, and `purge_all_parking_lots` (`causal_ingress_router.hpp`).

## 3. References

1. **Birman, K. P., & Joseph, T. A.** (1987). *Reliable communication in the presence of failures*.
