# SLABFLUX Orchestration Technology Map: Index

**Why it exists:** The `orchestration` subsystem coordinates multi-lane state propagation and `O(1)` network link failover without locks or dynamic memory allocation on the hot path.
**How it fits into SlabFlux:** `slabflux::orchestration` pairs a cache-aligned state space and atomic-bitmask propagation matrix (`state_manifold`, `distributed_state_matrix`) with an event-driven `failover_orchestrator` that unbinds dead routes and rebinds recovered conduits on the mesh router.

## 1. Topological Wiring
- [Blueprint: DAG Orchestration](./blueprint_orchestration.md) — API quick-reference, alignment invariants, and stub status for `state_manifold`, `distributed_state_matrix`, and `failover_orchestrator`.
- [Foundation: DAG Orchestration](./foundation_orchestration.md) — Hardware rationale for lock-free atomic activity bitmasks and `O(1)` route unbind/bind failover.

## Source-Aligned Header Docs
- [Distributed State Matrix Docs](./distributed_state_matrix.md) — Detailed specification of `state_manifold` and `distributed_state_matrix::propagate_state` in `distributed_state_matrix.hpp`.
