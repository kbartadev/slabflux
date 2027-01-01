# SLABFLUX Core Technology Map: Index

## Overview
- **Why it exists:** Standard C++ runtime abstractions—`malloc`/`new`, `std::mutex`, `std::string`, virtual dispatch, and OS-scheduled threads—introduce unbounded tail-latency spikes, cache-line bouncing, TLB misses, and memory fragmentation. The `core` subsystem replaces all of them with deterministic, zero-allocation, cache-line-aligned primitives.
- **How it fits in SlabFlux:** Positioned as the **foundational substrate** (`slabflux::core`), it supplies the NUMA-pinned memory pools, wait-free/lock-free SPSC and MPMC conduits, compile-time typelist pipelines, tagged pointers, LSN sequencing, and snapshot/replay engines upon which `io`, `net`, `bridge`, `compute`, `hft`, and `cluster` are built.

## 1. Hardware Topology & System Shielding
- [Topology Docs](./topology.md) | [Topology Blueprint](./blueprint_topology.md) | [Topology Foundation](./foundation_topology.md) — Aligns software data structures, thread scheduling, and NUMA allocation to physical CPU cache and socket boundaries.
- [Hardware Topology Docs](./hardware_topology.md) | [Hardware Topology Blueprint](./blueprint_hardware_topology.md) | [Headers Blueprint](./blueprint_topology_headers.md) | [Foundation](./foundation_hardware_topology.md) | [Alt Foundation](./hardware_topology_foundation.md) | [Headers Foundation](./foundation_topology_headers.md) — Deterministic thread-to-core pinning, cache-slice isolation verification, and multi-socket locality enforcement.
- [Cache Shield Docs](./cache_shield.md) | [Cache Shield Blueprint](./blueprint_cache_shield.md) | [Hot Path Alignment Docs](./hot_path_alignment.md) | [Hot Path Alignment Blueprint](./blueprint_hot_path_alignment.md) | [Hot Path Alignment Foundation](./foundation_hot_path_alignment.md) — Cache-line padding (`cache_shield`, `ArchitectureAligned`) to prevent false sharing, plus compiler section-placement and branch hints.
- [FPU Shield Docs](./fpu_shield.md) | [FPU Shield Blueprint](./blueprint_fpu_shield.md) | [FPU Shield Foundation](./foundation_fpu_shield.md) — Enforces `MXCSR` Flush-to-Zero (FTZ) and Denormals-Are-Zero (DAZ) modes (`slabflux::sys`) to avoid subnormal floating-point stalls.
- [TLB Warmup Docs](./tlb_warmup.md) | [TLB Warmup Blueprint](./blueprint_tlb_warmup.md) | [TLB Warmup Foundation](./foundation_tlb_warmup.md) — Proactive memory probing (`prime_tlb()`) to pre-fault pages and prime TLB/L1 entries before hot-path execution.

## 2. Memory Allocators & Pools
- [Eternal Memory Docs](./eternal_memory.md) | [Eternal Memory Blueprint](./blueprint_eternal_memory.md) | [Memory Foundation](./foundation_memory.md) — Physical write-through cache persistence primitives flushing contiguous virtual ranges out of the CPU cache hierarchy.
- [Validation Pool Docs](./validation_pool.md) | [Validation Pool Blueprint](./blueprint_validation_pool.md) | [Validation Pool Foundation](./foundation_validation_pool.md) — Segregated, zero-heap-allocation asynchronous worker pool for offloading background validation tasks off the hot path.
- [HugePage Allocator Docs](./hugepage_allocator.md) | [HugePage Allocator Blueprint](./blueprint_hugepage_allocator.md) | [Foundation](./foundation_hugepage_allocator.md) | [Alt Foundation](./hugepage_allocator_foundation.md) — Physically pinned 2 MB HugePage allocator (`allocate_huge_pinned`) eliminating demand-paging jitter and reducing TLB misses.
- [Rank-Aware Allocator Docs](./rank_aware_allocator.md) | [Rank-Aware Allocator Blueprint](./blueprint_rank_aware_allocator.md) | [Rank-Aware Allocator Foundation](./foundation_rank_aware_allocator.md) — Spaces large buffer allocations across DRAM ranks and channels to mitigate memory-controller bank conflicts.
- [Pinned Allocator (SPSC) Docs](./pinned_allocator_spsc.md) | [Blueprint](./blueprint_pinned_allocator_spsc.md) | [Header Blueprint](./blueprint_pinned_allocator_spsc.hpp.md) | [Foundation](./foundation_pinned_allocator_spsc.md) | [Alt Foundation](./pinned_allocator_spsc_foundation.md) — NUMA-bound (`mbind`) Single-Producer Single-Consumer slab allocator for zero-allocation object recycling.
- [MPSC Pool Docs](./mpsc_pool.md) | [MPSC Pool Blueprint](./blueprint_mpsc_pool.md) | [MPSC Pool Foundation](./foundation_mpsc_pool.md) — Asymmetric slab pool pairing a single-producer thread-local O(1) LIFO stack with lock-free multi-consumer reclamation.
- [MPMC Pool Docs](./mpmc_pool.md) | [MPMC Pool Blueprint](./blueprint_mpmc_pool.md) | [MPMC Pool Foundation](./foundation_mpmc_pool.md) — Wait-free, fixed-capacity Multi-Producer Multi-Consumer slab allocator sharding free-lists to avoid ABA and contention.

## 3. Lock-Free Conduits & Ring Buffers
- [Diffusion Conduits Docs](./diffusion_conduits.md) | [Diffusion Conduits Blueprint](./blueprint_diffusion_conduits.md) | [Conduit Foundation](./foundation_conduit.md) — Hugepage-backed lock-free ring/matrix channels replacing centralized head/tail counters with AVX2-swept 1-byte atomic state arrays.
- [SPSC Conduit Docs](./spsc_conduit.md) | [SPSC Conduit Blueprint](./blueprint_spsc_conduit.md) | [Foundation](./foundation_spsc_conduit.md) | [Alt Foundation](./spsc_conduit_foundation.md) — Wait-free Single-Producer Single-Consumer ring buffer for trivially copyable (`ConduitElement`) payloads and raw pointer handoff.
- [SPSC Ring Conduit Docs](./spsc_ring_conduit.md) | [SPSC Ring Conduit Blueprint](./blueprint_spsc_ring_conduit.md) | [SPSC Ring Conduit Foundation](./foundation_spsc_ring_conduit.md) — SPSC ring buffer exposing separate reserve and commit phases for zero-copy, in-place payload construction across threads.
- [MPMC Conduit Docs](./mpmc_conduit.md) | [MPMC Conduit Blueprint](./blueprint_mpmc_conduit.md) | [Foundation](./foundation_mpmc_conduit.md) | [Alt Foundation](./mpmc_conduit_foundation.md) — Sequence-validated bounded Multi-Producer Multi-Consumer ring buffer for many-to-many thread communication.
- [MPMC Sharded Conduit Docs](./mpmc_sharded_conduit.md) | [MPMC Sharded Conduit Blueprint](./blueprint_mpmc_sharded_conduit.md) | [MPMC Sharded Conduit Foundation](./foundation_mpmc_sharded_conduit.md) — Sharded Vyukov MPMC ring architecture splitting traffic across parallel hardware lanes to minimize RFO cache-line bouncing.

## 4. Compute & Deterministic Execution
- [Vector Lane Engine Docs](./vector_lane_engine.md) | [Vector Lane Engine Blueprint](./blueprint_vector_lane_engine.md) | [Vector Lane Foundation](./foundation_vector_lane_engine.md) — Data-parallel SIMD execution container (`slabflux::compute`) driving compile-time `KernelGraph` workloads over aligned arrays.
- [Handler Base Docs](./handler_base.md) | [Handler Base Blueprint](./blueprint_handler_base.md) | [Pipeline Foundation](./foundation_pipeline.md) — Compile-time handler and event metadata model used by `pipeline<Handlers...>` to build type DAGs and execution phases.
- [Context Vault Docs](./context_vault.md) | [Context Vault Blueprint](./blueprint_context_vault.md) | [Context Vault Foundation](./foundation_context_vault.md) — Statically typed, stack-resident tuple storage (`slabflux::pipeline`) for heterogeneous per-handler execution contexts.
- [Dispatcher Docs](./dispatcher.md) | [Dispatcher Blueprint](./blueprint_dispatcher.md) | [Dispatcher Foundation](./foundation_dispatcher.md) — Compile-time, zero-virtual-dispatch event routing (`pipeline`, `dispatch_unroller`, `demuxer`) over 16-bit tagged pointers.
- [Compute Logic Docs](./compute_logic.md) | [Compute Logic Blueprint](./blueprint_compute_logic.md) | [Compute Logic Foundation](./foundation_compute_logic.md) — Compile-time O(1) logic enforcement, branchless primitives (`slabflux::logic`), and TSC-pegged deterministic flow control.

## 5. Mesh & Distributed Causality
- [Causal Mesh Docs](./causal_mesh.md) | [Causal Mesh Blueprint](./blueprint_causal_mesh.md) | [LSN Engine Blueprint](./blueprint_lsn_engine.md) | [LSN Engine Foundation](./foundation_lsn_engine.md) — Zero-copy causal-ordered event replication across cluster nodes paired with lock-free global LSN ordering and horizon tracking.
- [Failover Orchestrator Docs](./failover_orchestrator.md) | [Failover Orchestrator Blueprint](./blueprint_failover_orchestrator.md) — Lightweight route-lifecycle handler (`slabflux::orchestration`) managing link-failure detachment and recovery reattachment.
- [Hotpatch Bridge Docs](./hotpatch_bridge.md) | [Hotpatch Bridge Foundation](./hotpatch_bridge_foundation.md) — Lock-free atomic pointer-pivoting (`slabflux::bridge`) enabling live `LogicT` handler replacement without stopping worker threads.
- [Timing Wheel Docs](./timing_wheel.md) | [Timing Wheel Blueprint](./blueprint_timing_wheel.md) | [Foundation](./foundation_timing_wheel.md) | [Alt Foundation](./timing_wheel_foundation.md) — Linux-kernel-style hierarchical cascading timing wheel providing O(1) timer insertion, cancellation, and expiration.
- [Tagged Pointer Docs](./tagged_pointer.md) | [Tagged Pointer Blueprint](./blueprint_tagged_pointer.md) | [Tagged Pointer Foundation](./foundation_tagged_pointer.md) — 8-byte `tagged_pointer` packing a 16-bit metadata tag and 48-bit x86-64 canonical address for branchless type demuxing.
- [Wire Frame LSN Docs](./wire_frame_lsn.md) | [Wire Frame LSN Blueprint](./blueprint_wire_frame_lsn.md) | [Wire Frame LSN Foundation](./foundation_wire_frame_lsn.md) — Binary-stable, cache-line-aligned wire and journal envelope (`wire_frame_lsn<T>`) stamping payloads with deterministic LSNs.

## 6. Text Representation & Serialization
- [Fixed String Docs](./fixed_string.md) | [Fixed String Blueprint](./blueprint_fixed_string.md) | [Fixed String Foundation](./foundation_fixed_string.md) — Compile-time-bounded, stack-allocated inline string eliminating heap allocation and allocator fragmentation.
- [Smart String Docs](./smart_string.md) | [Smart String Blueprint](./blueprint_smart_string.md) | [Smart String Foundation](./foundation_smart_string.md) — Pool-backed RAII string wrapper (`basic_smart_string<ChunkPool>`) over `fragmented_string` and `string_service`.
- [String Service Docs](./string_service.md) | [String Service Blueprint](./blueprint_string_service.md) | [String Service Foundation](./foundation_string_service.md) — Stateless, zero-heap-allocation string manipulation engine operating over relocatable `fragmented_string` handles.
- [Trivial Serializer Docs](./trivial_serializer.md) | [Trivial Serializer Blueprint](./blueprint_trivial_serializer.md) | [Alt Foundation](./trivial_serializer_foundation.md) | [Meta Blueprint](./blueprint_meta.md) | [Meta Foundation](./foundation_meta.md) — Zero-copy trivial serialization (`bound_sink.hpp`), boundary flow control, and compile-time metaprogramming primitives (`meta.hpp`).

## 7. Telemetry & State Recovery
- [Telemetry Docs](./telemetry.md) | [Telemetry Blueprint](./blueprint_telemetry.md) | [Telemetry Foundation](./foundation_telemetry.md) — Lock-free, zero-allocation throughput observability (`slabflux::supplemental`) avoiding mutexes and I/O on the compute path.
- [Snapshot Engine Docs](./snapshot.md) | [Snapshot Engine Blueprint](./blueprint_snapshot.md) | [Snapshot Foundation](./foundation_snapshot.md) — Non-blocking `O_DIRECT` state snapshotting and recovery backed by Linux `io_uring` (`IORING_SETUP_SQPOLL`).
- [Replay Saga Docs](./replay_saga.md) | [Replay Saga Blueprint](./blueprint_replay_saga.md) | [Foundation](./foundation_replay_saga.md) | [Alt Foundation](./replay_saga_foundation.md) — Deterministic state reconstruction engine memory-mapping LSN-indexed `wire_frame_lsn` journals for crash recovery.
- [Integrity Watchdogs Docs](./integrity_watchdogs.md) | [Integrity Watchdogs Blueprint](./blueprint_integrity_watchdogs.md) | [Integrity Watchdogs Foundation](./foundation_integrity_watchdogs.md) — Inline memory guards, CRC32-C checksums, and non-blocking liveness/deadlock watchdogs (`slabflux::sys`).
- [Autotelic Chrysalis Docs](./autotelic_chrysalis.md) | [Autotelic Chrysalis Blueprint](./blueprint_autotelic_chrysalis.md) | [Autotelic Chrysalis Foundation](./foundation_autotelic_chrysalis.md) — 512-bit AVX-512 BITALG integrity envelope (`slabflux::net`) validating trivially copyable payloads via Indexical Exhaustion.

## 8. Network I/O
- [Fused Nexus Node Docs](./fused_nexus_node.md) | [Fused Nexus Node Blueprint](./blueprint_fused_nexus_node.md) | [Foundation](./foundation_fused_nexus_node.md) | [Alt Foundation](./fused_nexus_node_foundation.md) — Kernel-bypass network ingress gateway fusing `io_uring` Multishot Buffer Rings and `SQPOLL` with pinned SHM buffers.
- [Durable Journal Docs](./durable_journal.md) | [Durable Journal Blueprint](./blueprint_durable_journal.md) | [Durable Journal Foundation](./foundation_durable_journal.md) — Append-only, `mmap(MAP_SHARED | MAP_POPULATE)` persistent event journal (`slabflux::io`) for deterministic durability.

## 9. Additional Core Components, Blueprints & Foundations
- [ABA Elimination Blueprint](./blueprint_aba_elimination.md) | [Foundation](./foundation_aba_elimination.md) — Lock-free queueing, backpressure, layout verification, and ABA problem elimination via tagged/versioned indices.
- [Allocators Blueprint](./blueprint_allocators.md) | [Foundation](./foundation_allocators.md) — Architecture and rationale for pre-allocated conduits and memory arenas eliminating hot-path `malloc`/`new`.
- [Ancestor Expansion Docs](./ancestor_expansion.md) | [Blueprint](./blueprint_ancestor_expansion.md) — Compile-time event inheritance graph expansion (`slabflux::pipeline`) flattening hierarchies into a static DAG.
- [Asymmetric Dispersion Queue Docs](./asymmetric_dispersion_queue.md) | [Foundation](./asymmetric_dispersion_queue_foundation.md) — MPSC queue exploiting single-consumer asymmetry for a zero-CAS consumer drain path.
- [Branchless Engine Docs](./branchless_engine.md) | [Blueprint](./blueprint_branchless_engine.md) | [Foundation](./foundation_branchless_engine.md) — Deterministic core primitives and branch-minimized dispatch avoiding modulo division and mispredictions.
- [Buffer Flush Docs](./buffer_flush.md) — Low-level x86/x64 `force_lfb_drain` primitive draining CPU Load/Store Fill Buffers and Write-Combining buffers.
- [Causal Entity Docs](./causal_entity.md) — Cache-aligned entity model co-locating slab free-list metadata, spatial ownership bitmasks, and TAI temporal tracking.
- [CMake Hermetic Seal Docs](./cmake_hermetic_seal.md) — Root `CMakeLists.txt` C++20 configuration and hermetic build-system enforcement.
- [Compute Blueprint](./blueprint_compute.md) | [Foundation](./foundation_compute.md) — Core compute architecture eliminating vtables via SoA layouts, compile-time pipelines, and `consteval` verification.
- [Concurrency Blueprint](./blueprint_concurrency.md) — Overview of bounded lock-free conduits, SIMD diffusion matrices, hardware-clock flow control, and LSN reorder buffers.
- [Conduit Docs](./conduit.md) | [Blueprint](./blueprint_conduit.md) — Defines the `Conduit` C++20 concept and unified `conduit` alias across all lock-free transport channels.
- [Context Blueprint](./blueprint_context.md) | [Foundation](./foundation_context.md) — Lightweight ownership-stealing `context` handle separating per-event pipeline execution state from event payloads.
- [Context Pool Blueprint](./blueprint_context_pool.md) | [Foundation](./foundation_context_pool.md) — Grounding for compile-time, stack-resident tuple storage replacing heap-allocated context lookups.
- [Core Blueprint](./blueprint_core.md) | [Foundation](./foundation_core.md) — Primary `include/slabflux/core.hpp` umbrella header aggregating pools, conduits, pipelines, bridges, and runtime bootstrap.
- [Cross Orthogonal Queue Docs](./cross_orthogonal_queue.md) | [Foundation](./cross_orthogonal_queue_foundation.md) — 2D orthogonal matrix MPMC queue dispersing contention across cache-line-aligned rows without shared head/tail counters.
- [Demuxer Blueprint](./blueprint_demuxer.md) | [Foundation](./foundation_demuxer.md) — O(1) static event demultiplexing from `tagged_pointer` tokens without virtual dispatch or RTTI.
- [Diffusion Matrix Conduit Docs](./diffusion_matrix_conduit.md) — Statically-indexed, multi-lane lock-free MPMC conduit swept with AVX2 SIMD instructions.
- [Dispatch Unroller Docs](./dispatch_unroller.md) | [Blueprint](./blueprint_dispatch_unroller.md) — Compile-time event-to-handler dispatch engine (`slabflux::pipeline`) unrolling execution topology into flat inline code.
- [Event Gateway Docs](./event_gateway.md) — Data-flow controller bridging lock-free `Conduit` channels and `Pool` allocators with downstream event callbacks.
- [Extends Blueprint](./blueprint_extends.md) | [Foundation](./foundation_extends.md) — Compile-time policy parameterization, static layout contracts, and sink/serializer composition patterns.
- [Hardware Barrier Docs](./hardware_barrier.md) | [Foundation](./hardware_barrier_foundation.md) — Full hardware memory barrier (`hardware_barrier::seq_cst_fence`) preventing compiler and CPU load/store reordering.
- [HLC Clock Docs](./hlc_clock.md) | [Foundation](./hlc_clock_foundation.md) — Wait-free/lock-free 64-bit Hybrid Logical Clock (`slabflux::sys`) packing physical nanoseconds and logical counters.
- [Hole Puncher Docs](./hole_puncher.md) | [Foundation](./hole_puncher_foundation.md) — Fixed-size power-of-two reorder buffer quarantining out-of-order LSN items until gaps arrive or are tombstoned.
- [HTTP AVX Docs](./http_avx.md) | [Blueprint](./blueprint_http_avx.md) | [Foundation](./foundation_http_avx.md) — Zero-allocation, zero-copy SIMD HTTP/1.1 request parser (`slabflux::transport`) avoiding scalar delimiter-scanning branches.
- [Huge Slab Pool Docs](./huge_slab_pool.md) — Fixed-capacity, ABA-safe, lock-free MPMC/SHM slab allocator (`slab_allocator.hpp`) backed by page-aligned `mmap` memory.
- [Inverse Priority Blueprint](./blueprint_inverse_priority.md) — Compile-time priority extraction, duplicate-priority detection, and ordering traits (`slabflux::pipeline`).
- [IO Docs](./io.md) | [Blueprint](./blueprint_io.md) | [Foundation](./foundation_io.md) — Linux `io_uring` async transport (`slabflux::io`) and cache-bypassing non-temporal hardware streaming primitives.
- [Liveness Watchdog Docs](./liveness_watchdog.md) — Non-blocking liveness and stall detection (`slabflux::sys`) for pinned, spinning lock-free worker cores.
- [Managed Data Docs](./managed_data.md) — Lightweight RAII ownership wrapper (`managed_data<T, Pool>`) binding a pool-allocated `T*` to its originating `Pool`.
- [Memory Docs](./memory.md) | [Blueprint](./blueprint_memory.md) — Core zero-overhead memory primitives (`event_ptr<T>` and 8-byte `tagged_pointer`) in `slabflux::core`.
- [Memory Sanitizer Docs](./memory_sanitizer.md) — Memory boundary canary checking, debug poisoning (`integrity_guard.hpp`), and numerical sanitization primitives.
- [Meta Compiler Docs](./meta_compiler.md) — Documentation for the unified `pipeline.hpp` compile-time meta-compiler integration header.
- [Network Conduit Docs](./network_conduit.md) — Standard OS socket egress fallback engine (`standard_egress_gateway`) draining frames from conduits to sockets.
- [Offset Ptr Docs](./offset_ptr.md) | [Blueprint](./blueprint_offset_ptr.md) | [Foundation](./foundation_offset_ptr.md) — Self-relative 64-bit byte-offset pointer wrapper safe across process boundaries under ASLR in shared memory.
- [Ordered Diffusion Conduit Docs](./ordered_diffusion_conduit.md) — Lock-free, AVX2-swept, strictly ordered MPMC ring matrix avoiding centralized `fetch_add` ticket contention.
- [Orthogonal Manifold Docs](./orthogonal_manifold.md) | [Foundation](./orthogonal_manifold_foundation.md) — 2D orthogonal dimensional-routing MPMC queue scattering waiting threads across 64-byte cache-line-aligned rows.
- [Pendulum SPSC Conduit Docs](./pendulum_spsc_conduit.md) | [Foundation](./pendulum_spsc_conduit_foundation.md) — Bidirectional pendulum-indexed SPSC conduit eliminating circular wrap-around discontinuities for hardware prefetchers.
- [Phase Engine Blueprint](./blueprint_phase_engine.md) — Compile-time phase management and mutual-exclusivity guard (`slabflux::pipeline`) for the dispatch unroller.
- [Physical Layout Docs](./physical_layout.md) — Foundational physical constants and cache-line alignment/padding primitives governing hot-path data geometry.
- [Physics Docs](./physics.md) — Cache-sovereign non-temporal memory movement primitives bypassing L1/L2/L3 eviction for write-once artifacts.
- [Pinned Allocator Docs](./pinned_allocator.md) — Overview of NUMA-pinned SPSC and MPMC slab allocators replacing non-deterministic `malloc`/`new`.
- [Pipeline Docs](./pipeline.md) | [Blueprint](./blueprint_pipeline.md) | [Foundation](./pipeline_foundation.md) — Unified `pipeline.hpp` umbrella header and rationale for zero-vtable Cartesian compile-time dispatch.
- [Pipeline Lane Docs](./pipeline_lane.md) | [Foundation](./pipeline_lane_foundation.md) — Isolated, single-threaded execution cell coupling batch ingress, TCP stream defragmentation, session state, and dispatch.
- [Pool Blueprint](./blueprint_pool.md) | [Foundation](./foundation_pool.md) — Umbrella `pool.hpp` contract and topology selection guide across thread-local, SPSC, MPSC, and MPMC pools.
- [Reflection MOC Docs](./reflection_moc.md) — Static typelist metadata and compile-time reflection fallback mechanisms for `pipeline.hpp`.
- [Round Robin Poller Docs](./round_robin_poller.md) | [Foundation](./foundation_round_robin_poller.md) — Fair-share Fan-In multiplexer (`slabflux::bridge`) polling `NumInputs` upstream conduits without starvation.
- [Round Robin Switch Docs](./round_robin_switch.md) | [Foundation](./foundation_round_robin_switch.md) — Deterministic Fan-Out load balancer (`slabflux::bridge`) distributing `T*` pointers across `NumOutputs` conduits.
- [Routing Blueprint](./blueprint_routing.md) — Overview of lock-free fan-out/fan-in distribution, type demultiplexing, LSN reordering, and atomic hotpatching.
- [Runtime Domain Docs](./runtime_domain.md) | [Blueprint](./blueprint_runtime_domain.md) | [Foundation](./foundation_runtime_domain.md) | [Alt Foundation](./runtime_domain_foundation.md) — Layer 9 compile-time container (`runtime_domain_base`) segregating object pools by concrete event type.
- [Scoped Ptr Blueprint](./blueprint_scoped_ptr.md) | [Foundation](./foundation_scoped_ptr.md) — Lightweight, type-erased-deleter RAII smart pointer (`scoped_ptr`) for deterministic pool-object lifetime.
- [Sequence Generator Docs](./sequence_generator.md) — Monotonic, cache-line-isolated 64-bit atomic sequence generator issuing unique Logical Sequence Numbers (LSNs).
- [SF Node Ctx Docs](./sf_node_ctx.md) | [Foundation](./sf_node_ctx_foundation.md) — Sovereign Node Context (`sf_node_ctx`) managing allocated/committed LSN horizons and static peer/worker lookup tables.
- [Signature Router Blueprint](./blueprint_signature_router.md) — Compile-time SFINAE trait detection and static dispatch for handler `on(...)` signatures (`slabflux::pipeline`).
- [Slab Allocator Docs](./slab_allocator.md) — Predictable contiguous block slab allocator recycling fixed-size objects without heap allocation.
- [Snapshot Engine Docs](./snapshot_engine.md) | [Foundation](./snapshot_engine_foundation.md) — Asynchronous `O_DIRECT | O_SYNC` and `io_uring` state-snapshotting engine persisting large state without stalling the hot path.
- [Sovereign Core Docs](./sovereign_core.md) — Low-level `io_uring` (`IORING_SETUP_SQPOLL`) asynchronous I/O lifecycle primitive (`slabflux::core::core`) and node runtime.
- [Sovereign Time Docs](./sovereign_time.md) — Lock-free, syscall-free monotonic timeline (`sovereign_time.hpp`) immune to NTP drift and leap-second smearing.
- [Speculative Guard Docs](./speculative_guard.md) — Microarchitectural speculative-execution and Spectre-v1 bounds-check bypass mitigation primitives.
- [Static Config Docs](./static_config.md) — Flat, cache-line-aligned compile-time/static configuration structure avoiding runtime JSON/YAML parsing overhead.
- [String Blueprint](./blueprint_string.md) | [Foundation](./foundation_string.md) — Text representation architecture replacing `std::string` with `fixed_string` and pool-backed chunked strings.
- [String Headers Blueprint](./blueprint_string_headers.md) | [Foundation](./foundation_string_headers.md) — Header group overview for `fixed_string`, SSO + chunked `smart_string`, and `string_service`.
- [Typelist Algebra Blueprint](./blueprint_typelist_algebra.md) — Compile-time type-level list primitives (`slabflux::typelist`) powering topological sorting and pipeline dispatch.

## Source-Aligned Header Docs
- [Bound Sink Docs](./bound_sink.md) — Layer 7–8 boundary and network adaptation primitives (`bound_sink` and `trivial_serializer`).
- [Chip Genesis Docs](./chip_genesis.md) — Legacy `@deprecated` standalone example snippet guarded by `SLABFLUX_ENABLE_LEGACY`.
- [EBR Reclamation Queue Docs](./ebr_reclamation_queue.md) — Deferred lock-free graveyard buffering retired object pointers by epoch for Epoch-Based Reclamation.
- [Epoch Manager Docs](./epoch_manager.md) — Zero-allocation Epoch-Based Reclamation (EBR) orchestrator coordinating safe reclamation across `MaxThreads` workers.
- [Local Pool Docs](./local_pool.md) — Zero-atomic, thread-local memory pool supporting single-cycle batch allocation and collective reclamation.
- [MPMC Hybrid Pool Docs](./mpmc_hybrid_pool.md) — Hardware-affine MPMC object pool minimizing cache-line bouncing on high-concurrency hotspots.
- [MPMC Matrix Conduit Docs](./mpmc_matrix_conduit.md) — Statically-sharded MPMC conduit optimized for SHM/IPC paths with compile-time producer/consumer lane mappings.
- [MPSC Hybrid Pool Docs](./mpsc_hybrid_pool.md) — Hybrid-reclamation MPSC memory pool combining HugePage OS control with lock-free multi-producer return.
- [Parity Verifier Docs](./parity_verifier.md) — Deterministic replay parity checker (`causal_parity_checker`) comparing live and replayed state snapshots.
- [Pinned Allocator Isolated Docs](./pinned_allocator_isolated.md) — Wait-free, ABA-protected MPMC slab allocator (`pinned_slab_allocator`) using an Isolated Cell architecture.
- [Prefetch Orchestrator Docs](./prefetch_orchestrator.md) — Software prefetching utility issuing non-blocking cache hints `Distance` slots ahead in pointer ring buffers.
- [SPSC Ring Pool Docs](./spsc_ring_pool.md) — SPSC-backed memory pool managing free pointers through an `spsc_ring_conduit` without ownership contention.
- [String Chunk Docs](./string_chunk.md) — Foundational fixed-size string chunk and `fragmented_string` handle primitives for heap-free text storage.
- [Thread Context Docs](./thread_context.md) — Zero-allocation thread-local `worker_id` identity primitive avoiding heap, mutex, and atomic contention.
- [Topology Traits Docs](./topology_traits.md) — Compile-time parameterized routing adapters over `spsc_conduit` and `mpmc_matrix_conduit`.

## Additional Components
- [Event Guard Docs](./event_guard.md) — Zero-cost, move-only RAII smart pointer automating cross-thread memory reclamation back to a pool.
- [Router Docs](./router.md) — Minimal compile-time routing interface (`cluster`, `router`, `bind_route`) for higher-level topology binding.
- [Stack Docs](./stack.md) — Manual `thread_stack_allocator` binding POSIX thread stacks to pre-allocated, memory-locked HugePage regions.
