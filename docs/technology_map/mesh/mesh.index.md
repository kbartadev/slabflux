# SLABFLUX Distributed Mesh Technology Map: Index

**Why it exists:** The `mesh` subsystem defines zero-copy causal wire metadata and wait-free ingress routing so multi-node event replication can feed the compute engine without intermediate serialization or dynamic allocation.
**How it fits into SlabFlux:** It bridges incoming cluster `wire_frame<T>` packets (carrying `origin_node_id`, `sequence_id`, and `causal_vector`) into `Engine::process(...)` and immediately recycles frame buffers back to the network allocator pool.

## 1. Sequenced Causal Broadcast
- [Blueprint: Distributed Mesh](./blueprint_dist.md) — API quick-reference and pool-ownership constraints for `causal_vector`, `wire_frame<T>`, and `causal_ingress_router`.
- [Foundation: Distributed Mesh](./foundation_dist.md) — Hardware alignment rationale for fixed 8-node vector clocks (`MAX_CLUSTER_NODES = 8`), DMA-ready wire frames, and ingress routing.

## 2. Components & Additional References
- [Causal Ingress Router Docs](./causal_ingress_router.md) — Detailed specification of `causal_ingress_router::on_raw_frame` dispatch, pool recycling, and parking-lot/liveness hooks.
