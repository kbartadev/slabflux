# SLABFLUX Automation Technology Map: Index

## Overview
- **Why it exists:** Connecting kernel-bypass network I/O and lock-free conduits to fixed-size SIMD tensor workloads without runtime polymorphism, `std::type_info` overhead, or heap allocation requires compile-time binding contracts and zero-overhead adapters.
- **How it fits in SlabFlux:** Positioned in the **Pipeline, Routing & Execution** layer (`slabflux::automation`), it bridges `io_uring` network pipelines and sharded lock-free conduits (`mpmc_sharded_conduit`) into concept-constrained `tensor_node` execution units.

## 1. Network Pipelines & Proxies
- [Fused Network Pipeline Docs](./fused_network_pipeline.md) — Two-stage, hardware-pinned network processing grid over a POSIX socket descriptor decoupling L4/L5 ingress and transport.
- [Conduit Proxy Docs](./conduit_proxy.md) — Zero-overhead adapter bridging `io::uring_egress`'s `PipelineLogic` callback contract into a sharded lock-free automation ring.

## 2. Tensor Bindings & Execution Nodes
- [Tensor Node Docs](./tensor_node.md) — Non-intrusive automation wrapper binding a fixed-size SIMD state matrix and `KernelMathPolicy` to `Tensor`-constrained input events.
- [Tensor Binding Docs](./tensor_binding.md) — Compile-time contract for passing external or internal tensor types into automation nodes without `std::type_info` or virtual dispatch.
- [Tensor Binding Base Docs](./tensor_binding_base.md) — Compile-time structural identity and SIMD alignment validation for automation nodes registered with the orchestrator.
