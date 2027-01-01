# Foundation: Active Environment ([`slabflux/rte/environment.hpp`](../../../include/slabflux/rte/environment.hpp))

## 1. Architectural Overview
Standard C++ applications scatter allocations across the heap, rely on OS thread scheduling, share L3 cache with noisy neighbors, and dispatch events through virtual interfaces or syscalls—all of which introduce unbounded latency jitter, page faults, NUMA cross-socket stalls, and cache-line thrashing on hot execution paths.

The `active_environment` (constructed by `environment_builder`) in `slabflux::rte` solves this by serving as the top-level runtime container and grand orchestrator of the entire SlabFlux execution timeline. It physically maps deterministic C++ logic onto bare-metal silicon, wiring together pre-allocated SPSC memory pools (`core::pinned_allocator_spsc`), lock-free conduits (`core::spsc_conduit`), `event_arbiter`, `error_arbiter`, Intel CAT L3 cache partitioning (`sys::cache_partitioner`), NUMA-local allocation, network/mesh wiring (`net::bimodal_shield_wiring`, `net::retransmission_buffer`, `mesh::causal_mesh`), `io_uring` networking, and `compute::simd_engine` into a single pinned, zero-syscall sovereignty loop (`run_compute()`) that never yields to the OS. Use `active_environment` when assembling and running a complete, deterministic SlabFlux node lifecycle.

## 2. Hardware Implementation Directives
- **Pre-Allocated Topology**: The `environment_builder` pre-allocates all `pinned_allocator_spsc` memory pools, completely abolishing dynamic allocations during the active lifecycle.
- **Intel CAT Isolation**: Enforces Cache Allocation Technology (`sys::cache_partitioner::enforce_exclusive_l3`) to permanently pin AI expert weights (CLOS 1) and Control paths (CLOS 2) directly into the L3 cache.
- **NUMA Memory Affinity**: Utilizes `allocate_on_local_node` to ensure that AI Engine memory is physically located on the RAM die closest to the Compute core.
- **Zero-Syscall Hot-Zone**: The `run_compute()` method is a strict spin-loop (`_mm_pause`). It utilizes SFINAE and C++20 Concepts to dispatch events across the ACI boundary without a single virtual pointer dereference.
- **Teleological Agnosia Integration**: Any fragmented payloads or numerical divergences detected dynamically trigger the `aphasic_horizon_` for structural decoupling, routing the execution pointer safely into a terminal void instead of crashing the process.

## 3. Bibliography & Proofs
1. **LMAX Exchange**. (2011). *The LMAX Architecture*. (Mechanical sympathy and single-threaded spin-loop event processing).
2. **Hennessy, J. L., & Patterson, D. A.** (2017). *Computer Architecture: A Quantitative Approach*. (NUMA architectures and Memory Affinity).
3. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*. (Pause instruction mechanics in tight spin-loops and CAT partitioning).

## API & Symbols Reference
- `class retransmission_buffer`
- `class nack_handler`
- `struct teleological_agnosia_policy`
- `struct error_arbiter_policy`
- `struct strict_exception_policy`
- `struct binary_config_payload`
- `struct route_context`
- `using WireFrame`
- `using NetAlloc`
- `using TimeAlloc`
- `using NetBus`
- `using AciEnvelope`
- `using ShieldConduit`
- `using BimodalShield`
- `using TimeBus`
- `using AdminBus`
- `using NackAlloc`
- `using NackBus`
- `using RetransBuffer`
- `using ArbiterObj`

## Internal Dependencies
- [`slabflux/core/sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp)
- [`slabflux/sys/cache_partitioner.hpp`](../../../include/slabflux/sys/cache_partitioner.hpp)
- [`slabflux/core/pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp)
- [`slabflux/core/fused_nexus_node.hpp`](../../../include/slabflux/core/fused_nexus_node.hpp)
- [`slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
- [`slabflux/sys/admin_interface.hpp`](../../../include/slabflux/sys/admin_interface.hpp)
- [`slabflux/sys/clock_node.hpp`](../../../include/slabflux/sys/clock_node.hpp)
- [`slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
- [`slabflux/net/state_streamer.hpp`](../../../include/slabflux/net/state_streamer.hpp)
- [`slabflux/compute/snapshot_engine.hpp`](../../../include/slabflux/compute/snapshot_engine.hpp)
- [`slabflux/mesh/causal_mesh.hpp`](../../../include/slabflux/mesh/causal_mesh.hpp)
- [`slabflux/mesh/causal_ingress_router.hpp`](../../../include/slabflux/mesh/causal_ingress_router.hpp)
- [`slabflux/compute/simd_engine.hpp`](../../../include/slabflux/compute/simd_engine.hpp)
- [`slabflux/rte/event_arbiter.hpp`](../../../include/slabflux/rte/event_arbiter.hpp)
- [`slabflux/rte/error_arbiter.hpp`](../../../include/slabflux/rte/error_arbiter.hpp)
- [`slabflux/sys/blackbox_recorder.hpp`](../../../include/slabflux/sys/blackbox_recorder.hpp)
- [`slabflux/sys/audit_ledger.hpp`](../../../include/slabflux/sys/audit_ledger.hpp)
- [`slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
- [`slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
- [`slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp)
- [`slabflux/net/egress_shield_wiring.hpp`](../../../include/slabflux/net/egress_shield_wiring.hpp)
- [`slabflux/net/retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp)
- [`slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
