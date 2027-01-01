# SLABFLUX Domain Technology Map: Index

## Overview
Domain state machines and AI/compute dispatchers require deterministic, O(1), allocation-free execution without virtual-dispatch overhead, data-dependent branch mispredictions, or unbounded dynamic containers. Within SlabFlux, the `slabflux::logic` and `slabflux::domain` layers define the compile-time contracts (`logic_expert`), branchless selection primitives, fixed-capacity containers, and Mixture-of-Experts (MoE) tensor dispatchers (`moe_dispatcher`) that consume events from `core` conduits and schedule work across SlabFlux allocators, timing wheels, and GPU/expert workers.

## 1. Domain Logic Models
- [Blueprint: Domain Logic](./blueprint_logic.md) — API reference for `logic_expert` concepts, branchless `blend`, `logic_manifold`, `array<T>`, and the `engine` base class in `slabflux::logic`.
- [Foundation: Domain Logic](./foundation_logic.md) — Hardware and compile-time rationale for concept-based static dispatch, `CMOV` branchless selection, and bitmask-indexed containers.

## 2. Components & Additional References
- [Causal Backbone Docs](./causal_backbone.md) — MoE tensor dispatcher (`moe_dispatcher`) coordinating pinned slab allocation, SPSC ingress, hierarchical timing-wheel expiration, and optional telemetry/error-arbiter sinks.

## Additional Components
- [MOE Spark Docs](./moe_spark.md) — Lightweight MoE task scheduler (`moe_dispatcher`) that pops `ai_tensor_entity` tasks and publishes GPU ownership via atomic bitmasks without freeing the slab slot.
