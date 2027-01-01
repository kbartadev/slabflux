# SLABFLUX Distributed Technology Map: Index

## Overview
Distributed SlabFlux nodes must maintain strict causal event ordering, fast failure detection, zero-CPU state replication, and durable transaction state across unreliable networks without introducing heap allocation, lock contention, or kernel-stack latency on the hot path. Sitting between external or inter-node network boundaries and the deterministic local execution mesh, the `slabflux::dist` subsystem stamps inbound requests into `mesh::wire_frame<T>`, resequences out-of-order packets by Logical Sequence Number (LSN), tracks cluster peer health via cache-aligned bitmasks, exposes memory slabs over RDMA, and records saga outcomes into durable journals.

## 1. Inter-Node Communication
Core indexing for reliable multicast, state synchronization, and cluster topologies.

## 2. Components & Additional References
- [Causal Sequencer Docs](./causal_sequencer.md) | [Foundation](./causal_sequencer_foundation.md) — Fixed-window (`2048`-slot) bitmask-backed packet resequencer that restores strict LSN order without heap allocation.
- [Compiler Blueprint](./blueprint_compiler.md) | [Foundation](./foundation_compiler.md) — Compile-time specialization and static memory layout guide for `dist` sequencing, discovery, routing, and saga components.
- [Dist Blueprint](./blueprint_dist.md) | [Foundation](./foundation_dist.md) — Architectural reference for bounded causal ordering, O(1) bitmask routing, and durable saga state transitions.
- [RDMA Fabric Docs](./rdma_fabric.md) — `libibverbs` (RoCEv2/InfiniBand) memory-slab registration with `IBV_ACCESS_RELAXED_ORDERING` for sub-microsecond, zero-CPU state replication.

## Source-Aligned Header Docs
- [Discovery Beacon Docs](./discovery_beacon.md) — Cluster presence payload (`beacon_payload`) advertising node ID, schema hash, build ID, and uptime (broadcast currently stubbed).
- [Distributed Mesh Router Docs](./distributed_mesh_router.md) — Flat 65,536-entry endpoint table and 64K-bit atomic health mask for O(1) healthy route discovery.
- [Durable Saga Orchestrator Docs](./durable_saga_orchestrator.md) — `saga_manager<JournalType>` emitting TSC-timestamped commit and abort markers into zero-copy durable journal slots.
- [Failover Signal Docs](./failover_signal.md) — Shared-memory `last_breath_packet` handshake recording the last valid LSN, reason code, and TSC timestamp during a panic or thermal halt.

## Additional Components
- [Gateway Node Docs](./gateway_node.md) — Ingress boundary that stamps external platform requests with node ID and monotonic sequence numbers into `mesh::wire_frame<T>`.
- [Node Directory Docs](./node_directory.md) — Fixed-capacity (`256`-peer) registry using a cache-aligned 256-bit atomic presence mask and `__builtin_ctzll` for L1-friendly active-peer discovery.
