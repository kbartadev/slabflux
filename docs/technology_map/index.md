# SLABFLUX Architecture: Master Technology Index

## What SlabFlux Is & Why It Exists
SlabFlux is a deterministic, zero-allocation C++20 ultra-low-latency execution engine designed for environments where tail latency, OS scheduling jitter, heap fragmentation, and lock contention are unacceptable (e.g., high-frequency trading gateways, real-time telemetry, and deterministic state-machine replication).

Instead of relying on dynamic memory allocation, mutexes, virtual dispatch, or standard kernel network stacks on the hot path, SlabFlux pre-allocates page-locked / NUMA-pinned memory (`core`, `sys`), communicates exclusively through cache-line-aligned lock-free/wait-free conduits (`core`, `bridge`), ingests and egresses frames via kernel-bypass I/O (`io`, `net`, `transport`), and enforces structural and temporal invariants at compile time and runtime (`pipeline`, `rte`, `security`, `mgmt`).

## End-to-End Execution & Data Flow
1. **Hardware & OS Hardening (`sys`, `hw`, `platform`, `runtime`)**: At startup (`sovereign_core.hpp` / `rte::ignition_manifest`), SlabFlux pins threads to isolated CPU cores, locks memory/HugePages, shields FPU/C-states, and calibrates TSC/PTP clocks.
2. **Ingress & Framing (`io`, `net`, `transport`)**: Network packets and IPC messages enter via `io_uring`, AF_XDP, DPDK, RIO, or POSIX fallbacks and are tokenized in-place with zero-copy parsers (HTTP/1.1, HTTP/2, JSON, TLS 1.3, raw UDP/TCP).
3. **Routing, Arbitration & Bridging (`pipeline`, `rte`, `bridge`, `reactor`, `orchestration`, `automation`)**: Compile-time typelist routers and lock-free bridges dispatch frames across admin, timer, and data planes without vtable indirection or buffer bloat.
4. **Domain Compute & State (`core`, `compute`, `hft`, `ai`, `logic`, `math`, `domain`, `workflow`)**: Business logic executes over pre-allocated pools and SIMD kernels (including FIX/ITCH/OUCH/MoldUDP64 codecs, limit order books, pre-trade risk, fixed-point math, and deterministic AI).
5. **Durability, Replication & Verification (`storage`, `dist`, `mesh`, `cluster`, `oracle`, `security`, `mgmt`, `debug`, `test`)**: State transitions are persisted to `O_DIRECT` append-only journals, replicated across causal meshes/RDMA fabrics, and continuously checked by hardware CRC32 seals, watchdogs, and replay validators.

## Reading Paths (Where to Start)
- **New to SlabFlux**: Start with [`core.hpp`](../../include/slabflux/core.hpp) and [`sovereign_core.hpp`](../../include/slabflux/sovereign_core.hpp), then read [`core`](./core/core.index.md), [`rte`](./rte/rte.index.md), and [`pipeline`](./pipeline/pipeline.index.md).
- **Networking & Kernel Bypass**: Read [`io`](./io/io.index.md) -> [`net`](./net/net.index.md) -> [`transport`](./transport/transport.index.md) -> [`bridge`](./bridge/bridge.index.md).
- **Trading & Execution**: Read [`hft`](./hft/hft.index.md) -> [`math`](./math/math.index.md) -> [`compute`](./compute/compute.index.md) -> [`storage`](./storage/storage.index.md).
- **Full Matrix & Header Audit**: See the [Master Technology Map Index](./global.index.md) and [Header Coverage Audit](./header_coverage.md) (399 / 399 headers documented and linked).

## Documentation Model
Every module follows the 3-Tier Documentation Model:
- **Component Docs (`<name>.md`)**: Exact architecture, memory layout/alignment, algorithms, and public API from the header.
- **Blueprints (`blueprint_<name>.md`)**: Concise integration and API quick-reference.
- **Foundations (`foundation_<name>.md` / `<name>_foundation.md`)**: Hardware, concurrency, and mathematical rationale grounded in the codebase.

## Top-Level Umbrella Headers
- [`include/slabflux/core.hpp`](../../include/slabflux/core.hpp) — Primary umbrella include aggregating core layouts, topologies, allocators, conduits, pipelines, bridges, gateways, and RTE ignition.
- [`include/slabflux/sovereign_core.hpp`](../../include/slabflux/sovereign_core.hpp) — Top-level `slabflux::engine<Logic>` bootstrapper orchestrating `rte::ignition_manifest::verify_all()`, `sys::stack_guard`, `sys::power_governor`, and `sys::fpu_shield`.
- [`include/slabflux/meta.hpp`](../../include/slabflux/meta.hpp) — Foundational `<tuple>` and `<cstdint>` metaprogramming base header.
- [`include/slabflux/integrity_seal.hpp`](../../include/slabflux/integrity_seal.hpp) — Hardware CRC32 (`_mm_crc32_u64`) running state-seal verifier (`slabflux::core::integrity_seal`).

## Architectural Layering
1. **Hardware, ABI & Platform**: [`sys`](./sys/sys.index.md), [`hw`](./hw/hw.index.md), [`platform`](./platform/platform.index.md), [`runtime`](./runtime/runtime.index.md) — CPU/NUMA topology, HugePages, FPU/power/stack shields, PTP/TSC clocks, and hardware telemetry.
2. **Core Primitives & Memory**: [`core`](./core/core.index.md), [`logic`](./logic/logic.index.md), [`math`](./math/math.index.md), [`compute`](./compute/compute.index.md) — Wait-free/lock-free SPSC & MPMC conduits, slab/pool allocators, SIMD kernels, and deterministic state machines.
3. **I/O, Networking & Wire Transport**: [`io`](./io/io.index.md), [`net`](./net/net.index.md), [`transport`](./transport/transport.index.md), [`storage`](./storage/storage.index.md) — Kernel-bypass (`io_uring`, AF_XDP, DPDK, RIO), zero-copy HTTP/JSON/TLS/TCP framing, and `O_DIRECT` durable journaling.
4. **Pipeline, Routing & Execution**: [`pipeline`](./pipeline/pipeline.index.md), [`bridge`](./bridge/bridge.index.md), [`rte`](./rte/rte.index.md), [`reactor`](./reactor/reactor.index.md), [`orchestration`](./orchestration/orchestration.index.md), [`automation`](./automation/automation.index.md), [`workflow`](./workflow/workflow.index.md) — Compile-time typelist routing, SHM IPC bridges, flow control, and dual-process reactor orchestration.
5. **Cluster, HFT, AI & Security**: [`dist`](./dist/dist.index.md), [`mesh`](./mesh/mesh.index.md), [`cluster`](./cluster/cluster.index.md), [`oracle`](./oracle/oracle.index.md), [`hft`](./hft/hft.index.md), [`ai`](./ai/ai.index.md), [`domain`](./domain/domain.index.md), [`security`](./security/security.index.md), [`mgmt`](./mgmt/mgmt.index.md), [`debug`](./debug/debug.index.md), [`test`](./test/test.index.md), [`supplemental`](./supplemental/supplemental.index.md) — FIX/ITCH/OUCH/MoldUDP64 codecs, limit order books, pre-trade risk, deterministic AI, cryptographic/lock-step verification, and replay/fault testing.

## Domains

### 1. [AI & Cognitive Core (AI)](./ai/ai.index.md)
Branchless neural token processing, cognitive stimuli, and deterministic inference kernels.
### 2. [Automation (AUTOMATION)](./automation/automation.index.md)
Fused network pipelines, conduit proxies, and concept-constrained tensor nodes and bindings.
### 3. [Synchronization Bridges (BRIDGE)](./bridge/bridge.index.md)
NUMA-local state publication, cross-context fences, SHM bridges, and asynchronous buffers.
### 4. [Cluster Topology (CLUSTER)](./cluster/cluster.index.md)
Multi-node environment configuration and quorum resolution mapping.
### 5. [Computational Kernels (COMPUTE)](./compute/compute.index.md)
AVX2/AVX-512 state processing engines, temporal limits, and cycle-budget enforcers.
### 6. [Deterministic Compute Matrix (CORE)](./core/core.index.md)
Branchless business logic engines, lock-free conduits, allocators, and deterministic state-reconstruction sagas.
### 7. [Debug & Audit (DEBUG)](./debug/debug.index.md)
Deep-state offline validation pipelines and zero-latency audit tracing.
### 8. [Distributed Systems (DIST)](./dist/dist.index.md)
Reliable multicast, state synchronization, causal sequencing, and RDMA fabric.
### 9. [Execution Workloads (DOMAIN)](./domain/domain.index.md)
Specialized execution workloads, context routing payloads, and macro state machines.
### 10. [High-Frequency Trading (HFT)](./hft/hft.index.md)
Multicast receivers, zero-copy protocol engines, and direct pipeline bypass tracks (see also [HFT Transport Index](./hft/transport.index.md)).
### 11. [Silicon & Cache Intrinsics (HW)](./hw/hw.index.md)
Hardware-level compiler intrinsics, cache demotion, FPGA offload, and benchmarks/tests.
### 12. [Mathematical Primitives (ALGO)](./hw/algo.index.md)
O(1) mathematical algorithms executed purely within general-purpose registers without branching.
### 13. [I/O & Hardware Abstraction Layer (IO)](./io/io.index.md)
Zero-copy kernel bypass mechanics, `io_uring`, AF_XDP, DPDK, RIO, POSIX fallbacks, hardware parsers, and IPC bridging.
### 14. [Deterministic Logic (LOGIC)](./logic/logic.index.md)
Fixed-size arrays, branchless bounds checking, and deterministic state machines.
### 15. [Quantitative Math (MATH)](./math/math.index.md)
Fixed-point arithmetic and vectorized quantitative pricing models.
### 16. [Distributed Mesh (MESH)](./mesh/mesh.index.md)
Distributed cluster vector clocks, causal broadcast, and out-of-order parking lots.
### 17. [Management Telemetry (MGMT)](./mgmt/mgmt.index.md)
Structural honesty telemetry monitors, lock-free error buffers, and nanoscope diagnostics.
### 18. [Networking & Topological Routing (NET)](./net/net.index.md)
Deterministic DAG routing, SPSC conduits, TCP OS-bypass engines, protocol boundary validations, and sequence logging.
### 19. [Oracle Nodes (ORACLE)](./oracle/oracle.index.md)
Ingress normalization, hardware timestamping, and atomic RDMA multicast sequencing.
### 20. [DAG Orchestration (ORCHESTRATION)](./orchestration/orchestration.index.md)
Multi-node state manifolds, SIMD matrix propagation, and O(1) route detachment.
### 21. [Compile-Time Pipeline (PIPELINE)](./pipeline/pipeline.index.md)
Typelist algebra, inverse priority ordering, signature routing, and phase engine mechanics.
### 22. [OS Platform Abstraction (PLATFORM)](./platform/platform.index.md)
OS abstraction primitives, thread affinity configurations, and hardware mappings.
### 23. [Run-Time Environment (RTE)](./rte/rte.index.md)
Run-time environment boundaries, arbiters, flow control, ignition manifest, and pipeline warming.
### 24. [Reactor (REACTOR)](./reactor/reactor.index.md)
Split-process Gateway and Brain reactor orchestration across NVMe journaling and shared-memory IPC.
### 25. [Runtime Lifecycle (RUNTIME)](./runtime/runtime.index.md)
Hardware core isolation, thread pinning affinity, and wait-free tight polling loops.
### 26. [Security & Defense (SECURITY)](./security/security.index.md)
Zero-latency ingress authenticity, memory defense architectures, and integrity shields.
### 27. [Asynchronous Storage (STORAGE)](./storage/storage.index.md)
Sector-aligned, `O_DIRECT` append-only journaling and durable sink write systems.
### 28. [Supplemental Utilities (SUPPLEMENTAL)](./supplemental/supplemental.index.md)
Environmental diagnostics, async logging, and active fault/chaos simulation engines.
### 29. [System ABI & Guards (SYS)](./sys/sys.index.md)
Uncore ratio locking, Intel CAT partitioning, watchdogs, attestation, and raw MCE monitors.
### 30. [Testing & Verification (TEST)](./test/test.index.md)
Deterministic fault injection, fuzzing, replay, and physical layout audits.
### 31. [Wire Transport Parsers & Producers (TRANSPORT)](./transport/transport.index.md)
Zero-allocation HTTP/1.1 & JSON DFA parsers, producers, SIMD utilities, and cross-cutting foundations.
### 32. [Workflow Pipelines (WORKFLOW)](./workflow/workflow.index.md)
Deterministic business logic, sovereign sagas, and zero-allocation state transitions.
