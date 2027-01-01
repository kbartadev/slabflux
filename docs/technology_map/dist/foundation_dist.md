# Foundation: Distributed Mesh Architecture

## 1. Theoretical & Hardware Foundation
Distributed execution across cluster nodes requires deterministic event ordering, fast failure detection, and durable transaction markers without incurring dynamic allocation or lock contention on the hot path:

- **Bounded Causal Ordering**: Out-of-order network packets are aligned to a contiguous Log Sequence Number (LSN) stream using a fixed-size sliding window and a `uint64_t` presence bitmask, allowing $O(1)$ readiness checks and contiguous batch extraction.
- **Bitmask Route Health Tracking**: Representing a 64K-node cluster (`uint16_t` node IDs) as a flat endpoint array paired with an 8 KB (`1024 x 64`-bit) `alignas(64)` atomic bitmask enables lock-free atomic node eviction (`__atomic_and_fetch` with `__ATOMIC_RELEASE`) and single-instruction healthy-route scanning.
- **Durable Saga Commit/Abort Markers**: Distributed state transitions emit fixed 64-byte cache-aligned `saga_context` records into a journal after a release memory fence (`std::atomic_thread_fence(std::memory_order_release)`), timestamped with the CPU Time Stamp Counter (`__rdtsc()`).
- **Schema-Verified Presence Signaling**: Nodes advertise their `node_id` and `schema_hash` via `beacon_payload` to establish cluster membership and schema compatibility.

## 2. Grounding in Codebase
- [`include/slabflux/dist/causal_sequencer.hpp`](../../../include/slabflux/dist/causal_sequencer.hpp): `network_packet` and `causal_sequencer` (`push_and_align`, `poll_ready`, `poll_batch` using `slots_` and `presence_masks_`).
- [`include/slabflux/dist/discovery_beacon.hpp`](../../../include/slabflux/dist/discovery_beacon.hpp): `beacon_payload` (`node_id`, `schema_hash`, `build_id[32]`, `uptime_ns`) and `broadcast_identity(uint16_t id, uint64_t schema)`.
- [`include/slabflux/dist/distributed_mesh_router.hpp`](../../../include/slabflux/dist/distributed_mesh_router.hpp): `remote_node_endpoint` and `mesh_orchestrator` (`cluster_map_`, `healthy_route_mask_`, and `on_node_failure(uint16_t node_id)`).
- [`include/slabflux/dist/durable_saga_orchestrator.hpp`](../../../include/slabflux/dist/durable_saga_orchestrator.hpp): `saga_status` (`pending`, `committed`, `aborted`), `saga_context` (`alignas(64)`), and `saga_manager<JournalType>` (`commit_global_state`, `abort_global_state`).

## 3. References
1. **Recio, R., et al.** (2007). *A Remote Direct Memory Access Protocol Specification*. RFC 5040.
2. **Kalia, M., Kaminsky, M., & Andersen, D. G.** (2016). *Design Guidelines for High Performance RDMA Systems*. USENIX ATC.
3. **Birman, K. P.** (2005). *Reliable Distributed Systems: Technologies, Web Services, and Applications*. Springer.
4. **Lamport, L.** (1978). *Time, Clocks, and the Ordering of Events in a Distributed System*. Communications of the ACM.
