# SlabFlux Cluster: Causal Mesh Router (`slabflux/cluster/causal_mesh.hpp`)

## 1. Architectural Overview
Implements zero-copy, POD-exact causal event replication across up to `MaxPeers` (default 32) peer TX conduits using a hardware-fused Hybrid Logical Clock (HLC).

## 2. Key Primitives
- **`CausalEventPayload` concept**: Requires convertible `causal_ts` (`uint64_t&`) and `origin_node_id` (`uint16_t&`) fields.
- **`causal_header`**: 16-byte aligned header (`causal_ts`, `origin_node_id`, `payload_size`, `_pad`).
- **`causal_mesh_router<ConduitType, MaxPeers>`**: Stores peer TX pipe pointers in a flat `std::array` and tracks `last_tsc_` / `logical_seq_` on separate cache lines; `replicate()` stamps outgoing events with `__rdtsc()`.
