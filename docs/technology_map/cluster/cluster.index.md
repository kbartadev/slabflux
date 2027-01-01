# SLABFLUX Cluster Technology Map: Index

## Overview
- **Why it exists:** Multi-node deployments require deterministic causal event replication and rapid, lock-free failover coordination across nodes without introducing serialization overhead or consensus stalls on the execution path.
- **How it fits in SlabFlux:** Positioned in the **Cluster, HFT, AI & Security** layer (`slabflux::cluster`), it pairs Hybrid Logical Clock (HLC) causal routing with a fixed 32-node membership and failover orchestrator backed by `core` conduits and `io` duplex transports.

## 1. Node Topology & Coordination
- Multi-node environment configuration, causal replication, and quorum/failover coordination.

## 2. Components
- [Causal Mesh Router Docs](./causal_mesh.md) — Zero-copy, POD-exact causal event replication across up to 32 peer TX conduits using a hardware-fused Hybrid Logical Clock (HLC).
- [Cluster Orchestrator Docs](./cluster_orchestrator.md) — Coordinates node lifecycle phases, wait-free failover execution, and O(1) health visibility across a fixed 32-node membership matrix.
