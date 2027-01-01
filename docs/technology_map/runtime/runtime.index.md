# SLABFLUX Runtime Technology Map: Index

## Why This Subsystem Exists
OS scheduler preemption, thread migration across cores, and dynamic loop dispatching introduce tail-latency spikes in event-processing nodes. The Runtime subsystem provides a minimal, deterministic single-thread execution loop that pins itself to a physical CPU core and polls statically bound conduits without blocking syscalls.

## How It Fits Into SlabFlux
The Runtime subsystem (`slabflux::runtime`) pairs a pre-allocated `slabflux::core::runtime_domain_base` memory domain with compile-time `conduit_binding` pairs inside `node_runtime`, driving continuous non-blocking `poll_rx` and `poll_tx` cycles across all bound I/O conduits.

## 1. Global Application Lifecycle
- [Blueprint: Runtime Manager](./blueprint_runtime.md) — Quick-reference for `pin_thread_to_core`, `conduit_binding`, and `node_runtime::run()` / `stop()` polling lifecycle.
- [Foundation: Runtime Manager](./foundation_runtime.md) — Theoretical and hardware rationale for core pinning, `std::tuple` / `std::apply` compile-time topology expansion, and 64-byte cache-line isolation.

## 2. Components & Additional References
- [Runtime Docs](./runtime.md) — Detailed specification of `node_runtime`, one-shot `on_dead` disconnect handling, core affinity primitives, and `runtime_domain_base` pool integration.
