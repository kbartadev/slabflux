# 🗺️ Technology Map Index

This directory serves as the master structural index for the **SLABFLUX** subsystem layout, component relationships, and internal dependency constraints. Each architectural module is isolated into its own domain tracking technical specifications, data flows, and API boundary configurations. See [Header Coverage Audit](./header_coverage.md) for the exact comparison against `include/slabflux/`.

---

## 🔲 Subsystem Navigation Matrix
| Subsystem Layer | Architectural Directive | Technology Blueprint | Foundation |
| :--- | :--- | :---: | :---: |
| [**Core**](./core/core.index.md) | Low-level clock steering, HugePage memory management, and SPSC/MPMC conduits. | [Blueprint](./core/blueprint_core.md) | [Foundation](./core/foundation_core.md) |
| [**IO**](./io/io.index.md) | Kernel-bypass ingress, io_uring orchestration, and zero-syscall networking. | [Blueprint](./io/blueprint_io.md) | [Foundation](./io/foundation_io.md) |
| [**Compute**](./compute/compute.index.md) | AVX2/AVX-512 state processing engines, temporal limits, and cycle-budget enforcers. | [Blueprint](./compute/blueprint_compute.md) | [Foundation](./compute/foundation_compute.md) |
| [**Bridge**](./bridge/bridge.index.md) | NUMA-local state publication seqlocks, cross-context fences, and asynchronous buffers. | [Blueprint](./bridge/blueprint_bridge.md) | [Foundation](./bridge/foundation_bridge.md) |
| [**HFT**](./hft/hft.index.md) | Multicast receivers, zero-copy protocol engines, and direct pipeline bypass tracks. | [Blueprint](./hft/blueprint_hft.md) | [Foundation](./hft/foundation_hft.md) |
| [**Net**](./net/net.index.md) | User-space network sockets, socket orchestration utilities, and packet ring buffers. | [Blueprint](./net/blueprint_net.md) | [Foundation](./net/foundation_net.md) |
| [**Transport**](./transport/transport.index.md) | Zero-allocation HTTP/1.1 & JSON DFA tokenizers and high-frequency wire parsers/producers. | [Index](./transport/transport.index.md) | [Kernel Bypass](./transport/kernel_bypass_foundation.md) |
| [**Storage**](./storage/storage.index.md) | Sector-aligned, O_DIRECT append-only Write-Ahead Logging write systems. | [Blueprint](./storage/blueprint_storage.md) | [Foundation](./storage/foundation_storage.md) |
| [**Platform**](./platform/platform.index.md) | OS abstraction primitives, thread affinity configurations, and hardware mappings. | [Blueprint](./platform/blueprint_os.md) | [Foundation](./platform/foundation_os.md) |
| [**Domain**](./domain/domain.index.md) | Specialized execution workloads, context routing payloads, and macro state machines. | [Blueprint](./domain/blueprint_logic.md) | [Foundation](./domain/foundation_logic.md) |
| [**Supplemental**](./supplemental/supplemental.index.md) | Environmental diagnostics, background telemetry exporters, and active fault simulators. | [Blueprint](./supplemental/blueprint_supplemental.md) | [Foundation](./supplemental/foundation_supplemental.md) |
| [**Workflow**](./workflow/workflow.index.md) | Deterministic business logic, zero‑allocation state transitions, and concept enforcement. | [Blueprint](./workflow/blueprint_logic.md) | [Foundation](./workflow/foundation_logic.md) |
| [**HW Layer**](./hw/hw.index.md) | Compiler-specific intrinsics, execution loop unrolling, and FPGA PCIe MMIO extensions. | [Blueprint](./hw/blueprint_intrinsics.md) | [Foundation](./hw/foundation_intrinsics.md) |
| [**Logic**](./logic/logic.index.md) | Fixed-size arrays, branchless bounds checking, and deterministic state machines. | [Blueprint](./logic/blueprint_logic.md) | [Foundation](./logic/foundation_logic.md) |
| [**Oracle**](./oracle/oracle.index.md) | Ingress normalization, hardware timestamping, and atomic RDMA multicast sequencing. | [Blueprint](./oracle/blueprint_oracle.md) | [Foundation](./oracle/foundation_oracle.md) |
| [**Security**](./security/security.index.md) | Zero-latency ingress authenticity and dual-core software lock-step verification checkers. | [Blueprint](./security/blueprint_security.md) | [Foundation](./security/foundation_security.md) |
| [**Test**](./test/test.index.md) | Measuring resilience via deterministic fault injection and hardware bit-flip simulations. | [Blueprint](./test/blueprint_test.md) | [Foundation](./test/foundation_test.md) |
| [**Runtime**](./runtime/runtime.index.md) | Hardware core isolation, thread pinning affinity, and wait-free tight polling loops. | [Blueprint](./runtime/blueprint_runtime.md) | [Foundation](./runtime/foundation_runtime.md) |
| [**Orchestration**](./orchestration/orchestration.index.md) | Multi-node state manifolds, SIMD matrix propagation, and O(1) route detachment. | [Blueprint](./orchestration/blueprint_orchestration.md) | [Foundation](./orchestration/foundation_orchestration.md) |
| [**Mesh**](./mesh/mesh.index.md) | Distributed cluster vector clocks and zero-allocation out-of-order parking lots. | [Blueprint](./mesh/blueprint_dist.md) | [Foundation](./mesh/foundation_dist.md) |
| [**Debug**](./debug/debug.index.md) | Deep-state offline validation pipelines and hardware-accelerated state hashing. | [Blueprint](./debug/blueprint_audit.md) | [Foundation](./debug/foundation_audit.md) |
| [**Sys**](./sys/sys.index.md) | Uncore ratio locking, Intel CAT sets partitioning, and raw MCE diagnostic monitors. | [Blueprint](./sys/blueprint_sys.md) | [Foundation](./sys/foundation_sys.md) |
| [**AI**](./ai/ai.index.md) | Neural token processing, AVX-512 GEMV kernels, and weight cryptographic attestation. | [Blueprint](./ai/blueprint_ai.md) | [Foundation](./ai/foundation_ai.md) |
| [**Management**](./mgmt/mgmt.index.md) | Structural honesty telemetry monitors, lock-free error buffers, and hardware fencing. | [Blueprint](./mgmt/blueprint_telemetry.md) | [Foundation](./mgmt/foundation_telemetry.md) |
| [**Cluster**](./cluster/cluster.index.md) | Multi-node environment configuration and quorum resolution mapping. | — | — |
| [**Dist**](./dist/dist.index.md) | Reliable multicast, state synchronization, causal sequencing, and RDMA fabric. | [Blueprint](./dist/blueprint_dist.md) | [Foundation](./dist/foundation_dist.md) |
| [**Math**](./math/math.index.md) | Fixed-point arithmetic and vectorized quantitative pricing models. | — | — |
| [**Pipeline**](./pipeline/pipeline.index.md) | Compile-time topology, typelist algebra, inverse priority, and phase routing. | — | [Typelist Foundation](./pipeline/foundation_typelist_algebra.md) |
| [**RTE**](./rte/rte.index.md) | Run-time environment boundaries, arbiters, flow control, and pipeline warming. | — | [Event Arbiter Foundation](./rte/event_arbiter_foundation.md) |
| [**Automation**](./automation/automation.index.md) | Fused network pipelines, conduit proxies, and concept-constrained tensor nodes/bindings. | [Fused Network Pipeline](./automation/fused_network_pipeline.md) | [Tensor Binding Base](./automation/tensor_binding_base.md) |
| [**Reactor**](./reactor/reactor.index.md) | Dual-process Gateway & Brain reactor pattern over NVMe journaling and shared-memory IPC. | [Reactor](./reactor/reactor.md) | — |

---

## 🏗️ Detailed Module Breakdown

### 1. Core Platform Layer (`slabflux::core`)
The foundation of the runtime loop execution engine. Handles lock-free memory layout reclamation, thread scheduling bypass mechanics, and high-frequency communication pipelines.
* **[Core Subsystem Index](./core/core.index.md)**: Central entry point for core primitives, memory management, and physical topologies.

### 2. Computational Kernels (`slabflux::compute`)
Hardware-accelerated mathematics and runtime lifecycle checking logic. Ensures computational safety without introducing branch evaluation latency.
* **[Compute Subsystem Index](./compute/compute.index.md)**: Full directory index of compute documentation.

### 3. Synchronization Bridges (`slabflux::bridge`)
Inter-thread and cross-core communication matrices separating execution planes while preventing cache line invalidation.
* **[Bridge Subsystem Index](./bridge/bridge.index.md)**: Full directory index of bridge documentation.

### 4. High-Frequency Trading Synapses (`slabflux::hft`)
Specialized ingestion and execution components designed for direct sub-microsecond line-rate evaluation.
* **[HFT Subsystem Index](./hft/hft.index.md)**: Full directory index of HFT documentation.

### 5. Network Topology Layer (`slabflux::net`)
Bypasses typical socket orchestration structures to drive raw inbound and outbound data arrays.
* **[Net Subsystem Index](./net/net.index.md)**: Full directory index of networking documentation.

### 6. Transport Protocol Translators (`slabflux::transport`)
Fast text interpretation systems converting raw wire bytes into structured runtime execution contexts.
* **[Transport Subsystem Index](./transport/transport.index.md)**: Index of HTTP/JSON parsers, producers, SIMD utilities, and foundational proofs.
* **[Baremetal HTTP Parser](./transport/baremetal_parser.md)** | **[Baremetal JSON Parser](./transport/baremetal_json_parser.md)** | **[HTTP AVX Parser](./transport/http_avx_parser.md)**

### 7. High-Performance Persistence (`slabflux::storage`)
Direct interaction layers handling non-volatile hardware write locations without thread stalling penalties.
* **[Storage Subsystem Index](./storage/storage.index.md)**: Full directory index of storage documentation.

### 8. Hardening Environment (`slabflux::platform`)
Abstracts and manages operating system configurations, thread pinning controls, and low-level resource masking definitions.
* **[Platform Subsystem Index](./platform/platform.index.md)**: Full directory index of platform documentation.

### 9. Execution Workloads (`slabflux::domain`)
User-space application contexts, message parsing definitions, and high-level behavioral matrices.
* **[Domain Subsystem Index](./domain/domain.index.md)**: Full directory index of domain documentation.

### 10. Operational Metrics (`slabflux::supplemental`)
Diagnostic instrumentation, environment variables validation, and background logging managers.
* **[Supplemental Subsystem Index](./supplemental/supplemental.index.md)**: Full directory index of supplemental documentation.

### 11. I/O Subsystem (`slabflux::io`)
Bare-metal ingress/egress orchestration layer utilizing kernel-bypass techniques.
* **[IO Subsystem Index](./io/io.index.md)**: Specifications for `io_uring` integration, zero-copy networking, and SQPOLL configurations.

### 12. Workflow (`slabflux::workflow`)
Deterministic business logic, zero-allocation state transitions, and concept enforcement.
* **[Workflow Subsystem Index](./workflow/workflow.index.md)**: Sovereign saga, state machine, blueprint, and foundation docs.

### 13. Hardware Layer (`slabflux::hw`)
Compiler-specific intrinsics, execution loop unrolling, cache demotion, and FPGA PCIe MMIO extensions.
* **[HW Subsystem Index](./hw/hw.index.md)**: Intrinsics, systolic dataflow, FPGA offload, benchmarks, and tests.
* **[Algorithms Index](./hw/algo.index.md)**: Fast ATOI and branchless mathematical primitives.

### 14. Logic (`slabflux::logic`)
Fixed-size arrays, branchless bounds checking, and deterministic state machines.
* **[Logic Subsystem Index](./logic/logic.index.md)**: Logic evaluator docs, blueprint, and foundation.

### 15. Oracle (`slabflux::oracle`)
Ingress normalization, hardware timestamping, and atomic RDMA multicast sequencing.
* **[Oracle Subsystem Index](./oracle/oracle.index.md)**: Oracle node blueprint and foundation.

### 16. Security (`slabflux::security`)
Zero-latency ingress authenticity, memory defense, and dual-core lock-step verification.
* **[Security Subsystem Index](./security/security.index.md)**: Security constraints, quintipartite memory defense, and integrity shields.

### 17. Test (`slabflux::test`)
Deterministic fault injection, fuzzing, replay, and physical layout audits.
* **[Test Subsystem Index](./test/test.index.md)**: Test simulation blueprint, foundation, and layout audit docs.

### 18. Runtime (`slabflux::runtime`)
Hardware core isolation, thread pinning affinity, and global application lifecycle management.
* **[Runtime Subsystem Index](./runtime/runtime.index.md)**: Runtime manager docs, blueprint, and foundation.

### 19. Orchestration (`slabflux::orchestration`)
Multi-node state manifolds, SIMD matrix propagation, and DAG topological wiring.
* **[Orchestration Subsystem Index](./orchestration/orchestration.index.md)**: DAG orchestration blueprint and foundation.

### 20. Mesh (`slabflux::mesh`)
Distributed cluster vector clocks, causal broadcast, and out-of-order parking lots.
* **[Mesh Subsystem Index](./mesh/mesh.index.md)**: Causal ingress router, blueprint, and foundation.

### 21. Debug & Audit (`slabflux::debug`)
Deep-state offline validation pipelines and zero-latency audit tracing.
* **[Debug Subsystem Index](./debug/debug.index.md)**: Audit logging blueprint and foundation.

### 22. System ABI (`slabflux::sys`)
Uncore ratio locking, Intel CAT partitioning, watchdogs, attestation, and raw MCE monitors.
* **[Sys Subsystem Index](./sys/sys.index.md)**: System ABI wrappers, hardware telemetry, guards, and foundations.

### 23. AI & Cognitive Core (`slabflux::ai`)
Branchless neural token processing, cognitive stimuli, and deterministic inference kernels.
* **[AI Subsystem Index](./ai/ai.index.md)**: Cognitive stimulus, synapse, deterministic AI core, blueprint, and foundations.

### 24. Management (`slabflux::mgmt`)
Out-of-band structural honesty telemetry monitors, lock-free error buffers, and nanoscope views.
* **[Management Subsystem Index](./mgmt/mgmt.index.md)**: Management nanoscope, telemetry blueprint, and foundation.

### 25. Cluster (`slabflux::cluster`)
Multi-node causal replication, quorum coordination, and SoA pulse-gate health tracking.
* **[Cluster Subsystem Index](./cluster/cluster.index.md)**: Causal mesh router and cluster orchestrator docs.

### 26. Distributed (`slabflux::dist`)
Reliable multicast, state synchronization, causal sequencing, and RDMA fabric.
* **[Dist Subsystem Index](./dist/dist.index.md)**: Causal sequencer, compiler, RDMA fabric, blueprints, and foundations.

### 27. Math (`slabflux::math`)
Fixed-point arithmetic and vectorized quantitative pricing models.
* **[Math Subsystem Index](./math/math.index.md)**: Fixed math, math, and transport docs.

### 28. Pipeline (`slabflux::pipeline`)
Compile-time topology, typelist algebra, inverse priority, and phase routing.
* **[Pipeline Subsystem Index](./pipeline/pipeline.index.md)**: Typelist algebra, signature router, phase engine, and foundations.

### 29. Run-Time Environment (`slabflux::rte`)
Run-time environment boundaries, arbiters, flow control, ignition manifest, and pipeline warming.
* **[RTE Subsystem Index](./rte/rte.index.md)**: Environment, event/error arbiters, flow controller, and pipeline warmer docs.

### 30. Automation (`slabflux::automation`)
Fused network pipelines, conduit proxies, and concept-constrained tensor nodes and bindings.
* **[Automation Subsystem Index](./automation/automation.index.md)**: Fused network pipeline, conduit proxy, tensor node, and tensor binding docs.

### 31. Reactor (`slabflux::reactor`)
Split-process Gateway and Brain reactor orchestration across NVMe journaling and shared-memory IPC.
* **[Reactor Subsystem Index](./reactor/reactor.index.md)**: Dual-process reactor loop documentation.
