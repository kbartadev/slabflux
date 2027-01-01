# SlabFlux Core: Causal Mesh ([`causal_mesh.hpp`](../../../include/slabflux/cluster/causal_mesh.hpp))

## 1. Architectural Overview
Naive distributed systems rely on dynamic hash-map peer lookups, out-of-order TCP/UDP delivery, and ad-hoc recovery paths, which introduce associative-container latency, non-deterministic state divergence when packets reorder or drop, and cluster-wide stalls when a single node restarts.

`causal_mesh` (`causal_mesh_router` and `causal_header`) is SlabFlux's deterministic cluster routing and causal-ordering layer—the overarching topological map defining the interconnected sovereignty of SlabFlux nodes. Rather than treating instances as isolated applications communicating blindly via TCP/IP, the mesh treats all configured cluster nodes as disjoint memory regions participating in a unified, deterministic state machine. It flattens cluster topology into an O(1) `node_directory` indexed by 8-bit `node_id`, enforces happens-before sequence order via `causal_sequencer`, `hlc_clock`, `hole_puncher`, and `nack_handler`, and coordinates shard-isolated state resets (`origin_reset_event`) via non-temporal stores. Integrated with `rte/environment.hpp`, `net/nack_handler.hpp`, `net/retransmission_buffer.hpp`, `compute/simd_engine.hpp`, `ai/deterministic_ai_core.hpp`, `dist/distributed_mesh_router.hpp`, and `dist/gateway_node.hpp`, it serves as the replication and routing backbone whenever state must remain strictly deterministic across multiple SlabFlux nodes.

## 2. Deterministic Routing Topology
To maintain O(1) multi-node routing, dynamic discovery protocols (like mDNS) are restricted to the initialization phase.
Once the `ignition_manifest` seals the boot sequence, the `causal_mesh` compiles a static layout:
- Every node in the cluster is assigned an immutable 8-bit `node_id`.
- The routing tables are flattened into an O(1) array (the `node_directory`).
- When a trade or AI stimulus needs to be forwarded to a specific execution shard, the mesh looks up the target socket/MAC address instantaneously via array indexing, avoiding associative maps.

## 3. Happens-Before Sequence Enforcement
The mesh enforces global transaction order using the `causal_sequencer`.
- All packets traversing the mesh are stamped with the Authoritative Node's LSN and the `hlc_clock` timestamp.
- If a node receives an event out of order (e.g., a switch drops a packet, causing LSN 105 to arrive before LSN 104), the `causal_mesh` physically quarantines LSN 105 in a `hole_puncher` buffer.
- The execution core stalls its progression on that specific stream until the `nack_handler` recovers LSN 104, ensuring the deterministic state matrix is never evaluated out-of-sequence.

## 4. Origin Reset and Spatial Quarantine
If a remote node suffers a catastrophic panic and restarts, its local state is wiped. 
The `causal_mesh` coordinates the `origin_reset_event`:
- When the rebooted node reconnects, the mesh broadcasts a reset signal across the cluster.
- The local `branchless_engine` traps this signal and uses non-temporal stores (`_mm512_stream_ps`) to zero out *only* the specific memory shard owned by the restarting node, leaving the rest of the cluster's active state completely untouched.

## API & Symbols Reference
- `concept CausalEventPayload`
- `struct causal_header`
- `class causal_mesh_router`
- `bind_peer()`
- `replicate()`
- `blast_to_all()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
