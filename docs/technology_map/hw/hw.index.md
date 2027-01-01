# SLABFLUX Hardware (HW) Technology Map: Index

## Overview
Achieving deterministic sub-microsecond latency requires direct control over CPU cache hierarchies, memory-ordering buffers, non-temporal PCIe streaming, and hardware-mapped GPU/SmartNIC offload paths without OS kernel or driver-stack overhead. The `slabflux::hw` subsystem (alongside referenced `core`, `bridge`, `compute`, and `transport` hardware primitives) provides SlabFlux's lowest-level silicon abstractions—intrinsics, cache-line shielding, non-temporal writers, spin backoff, PCIe BAR GPU bridges, systolic dataflow cells, and FPGA checksum offloads—used across the I/O, compute, and HFT pipelines.

## 1. Silicon Optimization
- [Cache Demotion Docs](./cache_demotion.md) | [Blueprint](./blueprint_cache_demotion.md) | [Foundation](./foundation_cache_demotion.md) — Architecture and header mapping for cache-line isolation (`cache_shield`), L3 partitioning, `_mm_cldemote`, and non-temporal streaming.

## 2. Components & Additional References
- [Algorithms Index](./algo.index.md) — Sub-index for hardware-oriented mathematical primitives (currently points to Math and HW indices).
- [Buffer Flush Docs](./buffer_flush.md) — x86-64 memory serialization barrier draining Write-Combining Buffers (WCB) and Load/Store Fill Buffers (LFB) via `force_lfb_drain()`.
- [Cache Shield Docs](./cache_shield.md) — `cache_shield<T, CacheLineSize>` wrapper padding structures to exact cache-line multiples to prevent false sharing.
- [Chip Telemetry Docs](./chip_telemetry.md) — Compile-time `msr_event` / `msr_reader` primitives for zero-overhead hardware MSR (`TSC`, `APERF`, `MPERF`) sampling.
- [FPGA Offload Foundation](./fpga_offload_foundation.md) — Rationale for pre-PCIe SmartNIC/FPGA checksum validation to drop corrupted frames before host cache pollution.
- [Integrity Guard Docs](./integrity_guard.md) — Head/tail canary wrapper (`0xCAFEBABECAFEBABE` / `0xDEADBEEFDEADBEEF`) and debug memory poisoning (`0xA5`) for slab blocks.
- [Intrinsics Docs](./intrinsics.md) | [Blueprint](./blueprint_intrinsics.md) | [Foundation](./foundation_intrinsics.md) — Cross-compiler abstractions for bit-scanning (`TZCNT`/`BSF`), `POPCNT`, prefetch hints, spin pauses, and 64-bit byte swaps.
- [Iron Ring Buffer Docs (see Compute)](../compute/iron_ring_buffer.md) — `iron_ring_buffer` (`signal_backbone`) cache-aligned power-of-two ring buffer with L1 prefetching and integrity checksums.
- [Isomorphic Matrix Bridge Docs](./isomorphic_matrix_bridge.md) | [Foundation](./isomorphic_matrix_bridge_foundation.md) — Driverless CPU-to-GPU shared PCIe BAR memory matrix using AVX-512 `_mm512_stream_si512` non-temporal stores.
- [Nanoscope Bridge Docs](./nanoscope_bridge.md) — 64-byte aligned lock-free telemetry ring (`nanoscope_bridge`) for zero-overhead observability events.
- [Non Temporal Writer Docs](./non_temporal_writer.md) — Cache-bypassing SIMD non-temporal streaming stores (`SSE`, `AVX2`, `AVX-512`) for sequential write-only traffic.
- [Signal Multiplexer Docs (see Compute)](../compute/signal_multiplexer.md) — Variadic compile-time signal broadcaster (`signal_multiplexer`), pipe `operator|`, and CAS-coordinated `simd_ring_buffer`.
- [Spin Backoff Docs](./spin_backoff.md) — Tiered `spin_backoff` helper mitigating SMT/pipeline contention during short waits and starvation under prolonged contention.
- [Systolic Dataflow Substrate Docs](./systolic_dataflow_substrate.md) | [Foundation](./systolic_dataflow_substrate_foundation.md) — Persistent GPU-side data-driven evaluation graph (`evaluating_cell`) with 128-byte L2 cache-sector-aligned `spatial_register`s.
- [Wire Protocol Docs](./wire_protocol.md) — Binary wire framing headers and fixed-size transport envelopes at SlabFlux ingress and egress boundaries.

## 3. Benchmarks & Tests
- [Evaluating Cell Benchmark](./evaluating_cell_benchmark.cpp) — GoogleTest microbenchmark simulating FMA computation across 128-byte aligned `spatial_register`s.
- [Evaluating Cell Test](./evaluating_cell_test.cpp) — GoogleTest unit test verifying deterministic vector addition on `evaluating_cell` `spatial_register`s.
