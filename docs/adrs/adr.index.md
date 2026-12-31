## SLABFLUX Architectural Decision Records (ADR)

## Architectural Decision Records (ADR) Index

Records of the critical design choices and trade-offs made during the development of SLABFLUX. The entries below retain the original index descriptions while matching the filenames and numbering currently present in `docs/adrs/`.

- [**ADR 001: Reject OOP Inheritance**](./adr.001.reject.oop.inheritance.md): Moving away from virtual inheritance and dynamic dispatch in favor of C++20 Concepts and structural recognition.
- [**ADR 002: Union-Based Slab Pool**](./adr.002.union.based.slab.pool.md): Using union-based storage to address object layout, lifetime, and aliasing concerns in slab pools.
- [**ADR 003: Hybrid Synchronization Topology**](./adr.003.hybrid.sync.topology.md): Allowing MPSC/MPMC coordination for control-plane logic while favoring SPSC communication on latency-sensitive data paths.
- [**ADR 004: Thread-Affinity Strategy**](./adr.004.thread.affinity.strategy.md): Pinning critical execution threads to selected CPU cores to reduce scheduling jitter and improve locality.
- [**ADR 005: Lifecycle Management**](./adr.005.lifecycle.management.md): Defining pointer ownership, explicit release, and allocation behavior in performance-critical paths.
- [**ADR 006: SIMD-Aligned Memory**](./adr.006.simd.aligned.memory.md): Using cache-line-aware alignment to support SIMD operations and reduce unintended sharing.
- [**ADR 007: Branchless Dispatch**](./adr.007.branchless.dispatch.md): Favoring compile-time dispatch and reducing unpredictable branches in hot-path routing.
- [**ADR 008: Deterministic Error Handling**](./adr.008.deterministic.error.handling.md): Favoring explicit error results and controlled failure paths over exception propagation during critical execution.
