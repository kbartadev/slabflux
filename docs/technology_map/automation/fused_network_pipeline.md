# SlabFlux Automation: Fused Network Pipeline (`slabflux/automation/fused_network_pipeline.hpp`)

## 1. Architectural Overview
`fused_network_pipeline` drives a two-stage, thread-pinned network processing grid over a socket descriptor. It decouples L4/L5 ingress defragmentation (`Stage1Lane` / `Stage1Route`) from downstream business execution (`Stage2Lane` / `Stage2Route`), with a compile-time `VectorizedStream` switch for SIMD streaming mode.

## 2. Components
- **`flat_binary_parser`**: Static fixed-frame parser returning `transport::parser_status::INCOMPLETE` when fewer than `sizeof(TargetFrame)` bytes are buffered and `OK` once a full frame is consumed.
- **`fused_network_pipeline<Stage1Lane, Stage1Route, Stage2Lane, Stage2Route, VectorizedStream>`**: Manages lifecycle state via `std::atomic<bool> running_` and dedicated worker threads (`ingress_thread_`, etc.) using `slabflux/core/hardware_topology.hpp`.
