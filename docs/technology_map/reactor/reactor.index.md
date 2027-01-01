# SLABFLUX Reactor Technology Map: Index

## Why This Subsystem Exists
Separating network-facing I/O from deterministic business logic across process boundaries isolates NIC polling and durable persistence from state-machine execution. The Reactor subsystem documents the legacy dual-process Gateway/Brain topology used as an architectural reference for split-process event processing.

## How It Fits Into SlabFlux
In the legacy `SLABFLUX_ENABLE_LEGACY` architecture, the Reactor subsystem sits above `io::durable_journal`, shared-memory conduits (`shm_duplex` / `shm_arena_duplex`), and `workflow::deterministic_saga`, bridging raw wire frame ingestion on the Gateway node to O(1) state transitions on the Brain node.

## 1. Dual-Process Reactor Architecture
- [Reactor Docs](./reactor.md) — Legacy (`@deprecated`, `SLABFLUX_ENABLE_LEGACY`) split-process Gateway (`run_gateway_node`) and Brain (`run_brain_node`) loops communicating over 2048-slot SPSC conduits and NVMe-backed journals.
