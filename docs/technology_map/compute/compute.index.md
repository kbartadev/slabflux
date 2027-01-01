# SLABFLUX Compute Technology Map: Index

## Overview
- **Why it exists:** General-purpose scalar loops, branching control flow, C++ exceptions, and non-deterministic math libraries destroy instruction-cache locality and introduce unbounded latency variance. The `compute` subsystem enforces branchless, SIMD-vectorized, bounded-stack, and cycle-budgeted execution with bit-exact replay parity.
- **How it fits in SlabFlux:** Positioned in the **Core Primitives & Memory** and **Domain Compute & State** layers (`slabflux::compute`), it executes business logic and numerical kernels over pre-allocated `core` slabs, feeds `storage`/`io` snapshots, and validates execution parity for `cluster` failover and `debug` replay.

## 1. Computation Models
- [AVX-512 Search Backend Docs](./avx512_search_backend.md) | [Foundation](./avx512_search_backend_foundation.md) — AVX-512 data-parallel search backend (`simd_engine.hpp`) performing vectorized lookups without branching.
- [Compute Blueprint](./blueprint_compute.md) | [Foundation](./foundation_compute.md) — Architecture overview and foundation for SIMD-vectorized kernels, ILP shadowing, drift diagnostics, and policy-driven execution.
- [Divergence Analyzer Docs](./divergence_analyzer.md) — Compares active engine state against a reference snapshot to detect specific SIMD lanes that have diverged across the distributed mesh.
- [Error Arbiter Docs](./error_arbiter.md) | [Foundation](./error_arbiter_foundation.md) — Pre-allocated, wait-free single-producer error reporting ring (`slabflux::rte`) replacing hot-path C++ exceptions.
- [HTTP AVX Docs (see Core)](../core/http_avx.md) — SIMD-accelerated, zero-allocation HTTP/1.1 parser eliminating scalar delimiter-scanning branch mispredictions.
- [Iron Ring Buffer Docs](./iron_ring_buffer.md) — Template alias in `signal_backbone.hpp` (`slabflux::conduit`) providing a cache-aligned, fixed-capacity signal ring buffer.
- [Kernels Docs](./kernels.md) — Metaprogrammed mathematical primitives and compile-time graph composition for fusing multi-step calculations in `vector_lane_engine`.
- [MDL State Array Docs](./mdl_state_array.md) — Minkowski Data Lattice State Array providing a cache-aligned, hardware-defended replacement for standard arrays in deterministic compute.
- [Numerical Sanitizer Docs](./numerical_sanitizer.md) — Zero-branching AVX-512 intrinsics (`numerical_sanitizer` and `stability_guard`) that intercept and cleanse NaN and drift-corrupted lanes.
- [Path Budget Docs](./path_budget.md) — Static path complexity and cycle-budget enforcement primitives defined in `path_guard.hpp`.
- [Physics Reactor Docs](./physics_reactor.md) — Deterministic event-driven compute reactor processing `stimulus_event` payloads in `slabflux::compute`.
- [Replay Manager Docs](./replay_manager.md) — Reconstructs failed node state from durable journals and warms CPU pipelines during cluster failover or recovery.
- [Replay Validator Docs](./replay_validator.md) — Computes state hashes (`compute_state_hash`) to verify bit-exact parity during deterministic journal replay and failover.
- [Reproducible Random Docs](./reproducible_random.md) — High-throughput deterministic PRNG producing bit-identical entropy across journal replay and node failover.
- [Signal Multiplexer Docs](./signal_multiplexer.md) — Signal multiplexing primitive defined in `conduit_primitives.hpp` (`slabflux::conduit`).
- [SIMD Engine Docs](./simd_engine.md) | [Foundation](./simd_engine_foundation.md) — Zero-branching `branchless_engine` orchestrating state transformations, sanitization, divergence traps, and egress signaling via AVX-512.
- [SIMD Ring Buffer Docs](./simd_ring_buffer.md) — Zero-allocation, cache-line-isolated sliding history window for fixed-dimension `simd_vector<Dim>` state.
- [Snapshot Engine Docs](./snapshot_engine.md) — Non-blocking `snapshot_manager` persisting large internal state matrices to NVMe storage without stalling the hot path.
- [Sovereign Signal Docs](./sovereign_signal.md) — Zero-copy, zero-syscall integrity envelope (`sovereign_signal<T>`) implementing Symplectic Resonance Fencing for small POD payloads.
- [Stack Monitor Docs](./stack_monitor.md) — Enforces a flat, non-recursive execution model (`SLAB_LEAF`, `SLAB_PURE`, `SLAB_FLATTEN`) so hot-path stack frames remain bounded.
- [State Observer Docs](./state_observer.md) — Non-blocking state observation and snapshot management (`snapshot_manager` in `state_observer.hpp`) for telemetry projection.
- [Timing Invariant Docs](./timing_invariant.md) — Lock-free Sequence Lock (`sovereign_observer<T>`) enabling non-intrusive, cross-plane state observation from background threads.
- [Vector Lane Engine Docs](./vector_lane_engine.md) | [Foundation](./vector_lane_engine_foundation.md) — Compile-time-parameterized SIMD execution engine mapping `KernelGraph` computations onto hardware vector lanes for L1 residency and ILP.

## Source-Aligned Header Docs
- [Axiomatic Vector Docs](./axiomatic_vector.md) — Gödel-Lattice axiomatic SIMD vector enforcing mathematical correctness of lane operations via Prime Factorization Posets.
- [ILP Shadowed Executor Docs](./ilp_shadowed_executor.md) — Executes AVX-512 FMA business logic concurrently with `VPCONFLICTD` hardware conflict-detection validation within the same ILP window.
- [Mathematical Policies Docs](./mathematical_policies.md) — Stateless, FMA-accelerated mathematical policy functors consuming pre-broadcasted SIMD parameter contexts.
- [Path Guard Docs](./path_guard.md) — Enforces static path complexity and instructs the compiler to emit linear, fully unrolled instruction traces without loop jitter.
- [SIMD Invariant Guard Docs](./simd_invariant_guard.md) — Compile-time concepts, alignment hints, cold-path hardware traps, and numeric sanitizers for vector lane processors.
- [Vector Lane 256 Docs](./vector_lane_256.md) — Fixed-point AVX2 stateful reduction engine maintaining `int32_t` lane states with deterministic fixed-point updates.

## Additional Components
- [Temporal Guard Docs](./temporal_guard.md) — In-band physical cycle-budget enforcer measuring elapsed CPU TSC cycles per tick without external watchdogs.
