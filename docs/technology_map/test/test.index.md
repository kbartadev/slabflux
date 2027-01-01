# SLABFLUX Testing Technology Map: Index

**Why it exists:** Non-deterministic, wall-clock-based fault injection and unverified compiler struct layouts make edge-case bugs impossible to reproduce reliably and expose systems to silent false sharing. The `test` subsystem provides deterministic, sequence-number-gated fault triggers and compile-time/runtime physical layout verification.

**How it fits into SlabFlux:** `chaos_injector` hooks into the event stream using Logical Sequence Numbers (`LSN`) to trigger faults at exact causal points for integrity and recovery validation, while `physical_layout_audit` verifies that `slabflux::core::physical_layout.hpp` enforces 64-byte cache-line alignment and NUMA allocation contracts.

## 1. Deterministic Fuzzing & Replay
- [Blueprint: Test Simulation](./blueprint_test.md) — Architectural role, API quick-reference, and current scaffold scope for deterministic LSN-gated fault injection.
- [Foundation: Test Simulation](./foundation_test.md) — Theoretical basis for grounding fault reproduction in Logical Sequence Numbers rather than wall-clock timing.

## 2. Components & Additional References
- [Physical Layout Audit Docs](./physical_layout_audit.md) — GoogleTest verification (`PhysicalLayoutTest`) of `CACHE_LINE_SIZE` (`64`), `padded_wrapper<T>` alignment, and `numa_allocator` sanity.

## Source-Aligned Header Docs
- [Chaos Injector Docs](./chaos_injector.md) — Lightweight `chaos_injector` utility evaluating `current_lsn == target_lsn_` with an `[[unlikely]]` branch hint to trigger deterministic failures.
