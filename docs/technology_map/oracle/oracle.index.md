# SLABFLUX Oracle Technology Map: Index

**Why it exists:** The `oracle` subsystem provides a deterministic ingress boundary that converts asynchronous, jittery external inputs into hardware-timestamped, integrity-checked envelopes before they enter cluster replication.
**How it fits into SlabFlux:** `slabflux::oracle` defines the fixed-size `external_event` frame and the `global_oracle` notarization/multicast interface (currently a skeleton over `platform/fabric.hpp`) intended to assign global LSNs and broadcast events across nodes.

## 1. External State Bridging
- [Blueprint: Oracle Nodes](./blueprint_oracle.md) — API quick-reference and implementation status for `external_event` and `global_oracle::notarize_and_multicast`.
- [Foundation: Oracle Nodes](./foundation_oracle.md) — Rationale for fixed 512-byte inline framing, hardware arrival timestamps, and cluster-wide LSN notarization.
