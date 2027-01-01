# SLABFLUX Bridge Technology Map: Index

## Overview
- **Why it exists:** Crossing execution boundaries—between kernel-bypass network ingress and compute cores, between deterministic hot paths and non-deterministic background telemetry/auditing, or across OS process boundaries via shared memory—creates risks of lock contention, torn reads, ASLR pointer invalidation, and latency spikes.
- **How it fits in SlabFlux:** Positioned in the **Pipeline, Routing & Execution** layer (`slabflux::bridge` and `slabflux::io`), it provides wait-free/lock-free SPSC and MPMC data bridges, seqlock-synchronized state slabs, monotonic LSN sequencing pulses, atomic hotpatch pointer swaps, and shared-memory IPC duplex transports.

## 1. Cross-Domain Bridges
- [Audit Blueprint](./blueprint_audit.md) | [Foundation](./foundation_audit.md) — Architectural blueprint and rationale for monotonic LSN association, non-blocking durable journaling, and deterministic bridge auditability.
- [Authoritative Bridge Docs](./authoritative_bridge.md) — Boundary arbiter in clustered HA environments that orders and normalizes external non-deterministic events into authoritative state.
- [Bridge Blueprint](./blueprint_bridge.md) | [Foundation](./foundation_bridge.md) — Minimal zero-copy hot-path ingress adapter (`slabflux::net::bridge`) connecting `wire_frame_lsn<Payload>` network frames directly to compute.
- [Bridge Sync Docs](./bridge_sync.md) | [Blueprint](./blueprint_bridge_sync.md) | [Foundation](./foundation_bridge_sync.md) — NUMA-aware, seqlock-synchronized SPSC and MPMC data and pointer-ownership bridges isolating the deterministic hot path from background domains.
- [Engine Pulse Docs](./engine_pulse.md) | [Blueprint](./blueprint_engine_pulse.md) | [Foundation](./engine_pulse_foundation.md) | [Foundation (foundation_engine_pulse)](./foundation_engine_pulse.md) — Zero-allocation SPSC ring-buffer dispatch chassis with monotonic LSN generation and transactional sequencing barriers.
- [Engine Pulse Bridge Docs](./engine_pulse_bridge.md) — Documentation mapping for sequencing bridge primitives implemented in `engine_pulse.hpp`.
- [Formal Blueprint](./blueprint_formal.md) | [Foundation](./foundation_formal.md) — State-machine invariants, seqlock linearizability, and memory-ordering models for formal verification of bridge primitives.
- [Hotpatch Bridge Blueprint](./blueprint_hotpatch_bridge.md) | [Foundation](./foundation_hotpatch_bridge.md) — Lock-free atomic pointer-swap wrapper enabling runtime replacement of live `LogicT` processors without stopping hot-path threads.
- [Round Robin Poller Blueprint](./blueprint_round_robin_poller.md) — Fair-share, lock-free Fan-In multiplexer aggregating `NumInputs` upstream conduits without source starvation.
- [Round Robin Switch Blueprint](./blueprint_round_robin_switch.md) — Deterministic, lock-free Fan-Out router distributing `T*` payload pointers across downstream conduits.
- [Shared State Slab Docs](./shared_state_slab.md) — Documentation mapping for `shared_state_slab` defined in `shared_state_buffer.hpp`.
- [SHM Arena Duplex Docs](./shm_arena_duplex.md) | [Blueprint](./blueprint_shm_arena_duplex.md) | [Foundation](./foundation_shm_arena_duplex.md) | [Foundation (shm_arena_duplex_foundation)](./shm_arena_duplex_foundation.md) — Bidirectional POSIX shared-memory (`shm_open` + `mmap`) descriptor transport handling ASLR-safe pointer-linked structures across processes.
- [SHM Bridge Docs](./shm_bridge.md) | [Blueprint](./blueprint_shm_bridge.md) | [Foundation](./foundation_shm_bridge.md) | [Foundation (shm_bridge_foundation)](./shm_bridge_foundation.md) — Zero-copy, lock-free cross-process IPC transport overlaying `spsc_ring_conduit` onto page-aligned shared memory.
- [SHM Inline Duplex Docs](./shm_inline_duplex.md) | [Blueprint](./blueprint_shm_inline_duplex.md) | [Foundation](./foundation_shm_inline_duplex.md) — Bidirectional, inline-payload shared-memory IPC channel tuned for high-frequency micro-bursts under 256 bytes.
- [Verification Docs](./verification.md) | [Blueprint](./blueprint_verification.md) | [Foundation](./foundation_verification.md) | [Foundation (verification_foundation)](./verification_foundation.md) — Compile-time and invariant verification suite enforcing deterministic state propagation and tear-free wide reads across bridge boundaries.

## Source-Aligned Header Docs
- [Conduit Primitives Docs](./conduit_primitives.md) — Core O(1) dataflow infrastructure providing functional pipeline composition (`operator|`) and multiplexing primitives.
- [Shared State Buffer Docs](./shared_state_buffer.md) — Zero-copy, NUMA-local `shared_state_slab` container using power-of-two bitmasking for O(1) slot access between Core and Engine.
- [Signal Backbone Docs](./signal_backbone.md) — Hardware-agnostic SIMD vector wrapper and cache-aligned, fixed-capacity ring buffer for high-frequency signal processing.

## Additional Components
- [Pipeline Docs](./pipeline.md) — Compile-time dispatch engine routing `core::event_ptr<Event>` and mutable `ContextType` through a static handler tuple.
