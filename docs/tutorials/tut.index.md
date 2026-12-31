# Mastery: SlabFlux Implementation Tracks

This index provides a structured path for engineers to master the deterministic mechanics of the SlabFlux Runtime Engine. Each track moves from high-level C++20 abstractions down to the physical properties of the silicon.

## Track 1: Core Memory & Routing Mechanics

### 1.0. The Sovereign Core & In-Place Topologies
- **File:** [`tut.1.0.sovereign_core_philosophy.md`](./tut.1.0.sovereign_core_philosophy.md)
- **Focus:** Axiom of In-Place Identity, base-event guards and static pipeline projections.

### 1.1. O(1) Memory Leasing
- **File:** [`tut.1.1.memory_leasing.md`](./tut.1.1.memory_leasing.md)
- **Focus:** HugePage-backed `spsc_pool`, `mlock`, LIFO reuse and RAII `managed_data` ownership.

### 1.2. Deterministic Dispatch & Context Vaults
- **File:** [`tut.1.2.deterministic_dispatch.md`](./tut.1.2.deterministic_dispatch.md)
- **Focus:** Cartesian dispatch, typelist ordering, SFINAE context injection and boolean halts.

### 1.3. Advanced Routing Matrices
- **File:** [`tut.1.3.advanced_routing.md`](./tut.1.3.advanced_routing.md)
- **Focus:** `round_robin_switch` fan-out, `cross_orthogonal_queue` and congestion-aware sharding.

### 1.4. Deterministic Unrolling & the 7D Dispatcher
- **File:** [`tut.1.4.deterministic_unrolling.md`](./tut.1.4.deterministic_unrolling.md)
- **Focus:** N × M compile-time unrolling, inverse-priority ordering and diamond linearization.

### 1.5. Memory Topologies & Context Vaults
- **File:** [`tut.1.5.context_vault_geometry.md`](./tut.1.5.context_vault_geometry.md)
- **Focus:** Contiguous context storage, compile-time extraction and handler signature matching.

### 1.6. The Pool Lifecycle & Perfect Forwarding
- **File:** [`tut.1.6.memory_pool_practice.md`](./tut.1.6.memory_pool_practice.md)
- **Focus:** `make_raw()`, managed `make()`, in-place construction and explicit `release()`.

### 1.7. Lock-Free Conduit Topologies
- **File:** [`tut.1.7.lockfree_conduit_topologies.md`](./tut.1.7.lockfree_conduit_topologies.md)
- **Focus:** Pendulum SPSC traversal, isolated cursors and VACUUM-based pointer signaling.

### 1.8. Orthogonal Manifolds & Atomic State Transitions
- **File:** [`tut.1.8.atomic_state_transitions.md`](./tut.1.8.atomic_state_transitions.md)
- **Focus:** Spatially distributed producer/consumer atomic cells and MPMC contention.

### 1.9. Diamond Inheritance & Static Linearization
- **File:** [`tut.1.9.diamond_inheritance.md`](./tut.1.9.diamond_inheritance.md)
- **Focus:** Topological sort, `priority<N>` tie-breaking and single base-handler invocation.

### 1.10. Breaking 500M msg/s & 69.7 ns RTT: Cross-Core SPSC & TSan Lab
- **File:** [`tut.1.10.cross_core_spsc_lab.md`](./tut.1.10.cross_core_spsc_lab.md)
- **Focus:** Pinned cross-core `spsc_ring_conduit` benchmarking, `_mm_pause()` on Zen 5, batch-64 bursts (3.67G/s), and ThreadSanitizer FIFO verification.

## Track 2: Runtime Environment & Orchestration

### 2.1. The Sovereign Ignition Phase
- **File:** [`tut.2.1.sovereign_ignition.md`](./tut.2.1.sovereign_ignition.md)
- **Focus:** `active_environment`, sealed execution, NUMA binding and core pinning.

### 2.2. Event Arbitration & Backpressure
- **File:** [`tut.2.2.event_arbitration.md`](./tut.2.2.event_arbitration.md)
- **Focus:** Priority channels, five-strike arbitration and 80/40 watermark flow control.

### 2.3. Cluster Failover Orchestration
- **File:** [`tut.2.3.failover_orchestrator.md`](./tut.2.3.failover_orchestrator.md)
- **Focus:** ACTIVE/PASSIVE/FAULT states, nexus locks and split-brain avoidance.

### 2.4. Execution Halts & Circuit Arbitration
- **File:** [`tut.2.4.execution_halts_theory.md`](./tut.2.4.execution_halts_theory.md)
- **Focus:** Boolean handler returns and guard-before-action pipeline truncation.

### 2.5. Graceful Drain & the Poison Pill
- **File:** [`tut.2.5.graceful_drain_practice.md`](./tut.2.5.graceful_drain_practice.md)
- **Focus:** SIGINT signaling, poison-pill shutdown, conduit draining and reclamation.

### 2.6. Compile-Time Tag Demuxing
- **File:** [`tut.2.6.static_demux_logic.md`](./tut.2.6.static_demux_logic.md)
- **Focus:** `tagged_pointer`, static `demuxer` routing and typed transport separation.

## Track 3: Vectorized Compute & AI

### 3.1. Branchless Vector Lanes
- **File:** [`tut.3.1.vector_lanes.md`](./tut.3.1.vector_lanes.md)
- **Focus:** AVX-512 aligned loads, masks, blending and SIMD pricing transformations.

### 3.2. Deterministic Cognitive Inference
- **File:** [`tut.3.2.cognitive_inference.md`](./tut.3.2.cognitive_inference.md)
- **Focus:** `cognitive_stimulus`, static model weights and FMA evaluation.

### 3.3. AVX-512 Saturation
- **File:** [`tut.3.3.avx512_saturation.md`](./tut.3.3.avx512_saturation.md)
- **Focus:** `vector_lane_engine` SIMD propagation and branch-avoidant processing.

### 3.4. Snapshot Engines & State Recovery
- **File:** [`tut.3.4.snapshot_engines_theory.md`](./tut.3.4.snapshot_engines_theory.md)
- **Focus:** Context vault snapshots, preallocated slots, async persistence and replay.

### 3.5. Chasing 18.77 GiB/s: AES-128-GCM with VAES & VPCLMULQDQ
- **File:** [`tut.3.5.vaes_aes_gcm_optimization.md`](./tut.3.5.vaes_aes_gcm_optimization.md)
- **Focus:** 14.1× verified speedup from 1-block scalar AES-NI to 256B 4-ZMM stitched VAES + VPCLMULQDQ, Horner-8/16 GHASH, and UBSan-clean nonce handling.

## Track 4: Hardware Isomorphism & Telemetry

### 4.1. Systolic Dataflow (SSDS) Offload
- **File:** [`tut.4.1.ssds_offload.md`](./tut.4.1.ssds_offload.md)
- **Focus:** PCIe write-combining emission slots and persistent GPU evaluating cells.

### 4.2. Hardware Signal Multiplexing
- **File:** [`tut.4.2.signal_multiplexing.md`](./tut.4.2.signal_multiplexing.md)
- **Focus:** Variadic fold-expression broadcasts across storage and network boundaries.

### 4.3. Hardware Isomorphism
- **File:** [`tut.4.3.hardware_isomorphism.md`](./tut.4.3.hardware_isomorphism.md)
- **Focus:** Non-temporal PCIe streaming, phase matching and spatial register alignment.

### 4.4. NUMA Affinity & Cache-Line Isolation
- **File:** [`tut.4.4.numa_affinity_laws.md`](./tut.4.4.numa_affinity_laws.md)
- **Focus:** Hardware interference alignment, NUMA-local pools and thread affinity.

## Track 5: I/O, Transport & Networking

### 5.1. Zero-Syscall Kernel Bypass
- **File:** [`tut.5.1.zero_syscall_bypass.md`](./tut.5.1.zero_syscall_bypass.md)
- **Focus:** `io_uring` SQPOLL and `network_conduit` shared-memory ingress.

### 5.2. Durable Hardware Journaling
- **File:** [`tut.5.2.durable_journaling.md`](./tut.5.2.durable_journaling.md)
- **Focus:** `O_DIRECT` NVMe records, sector alignment and LSN recovery.

### 5.3. Zero-Blocking I/O Theory
- **File:** [`tut.5.3.zero_blocking_io_theory.md`](./tut.5.3.zero_blocking_io_theory.md)
- **Focus:** SPSC journal handoff and isolated `io_uring` storage polling.

### 5.4. io_uring Practice
- **File:** [`tut.5.4.io_uring_practice.md`](./tut.5.4.io_uring_practice.md)
- **Focus:** `durable_sink` pipeline integration and asynchronous audit-event submission.

## Track 6: Supplemental Resilience

### 6.1. Deterministic Fault Injection
- **File:** [`tut.6.1.chaos_engine.md`](./tut.6.1.chaos_engine.md)
- **Focus:** Seeded `chaos_engine` drops, saturation and phase-tag corruption testing.

### 6.2. Out-of-Order Quarantine
- **File:** [`tut.6.2.hole_puncher.md`](./tut.6.2.hole_puncher.md)
- **Focus:** `hole_puncher` LSN buffering, contiguous flushes and jitter recovery.

### 6.3. Intel CAT Cache Isolation
- **File:** [`tut.6.3.cache_partitioner.md`](./tut.6.3.cache_partitioner.md)
- **Focus:** Intel RDT, resctrl classes of service and noisy-neighbor isolation.

### 6.4. MPMC Conduits & Mesh Contention
- **File:** [`tut.6.4.mpmc_mesh_contention.md`](./tut.6.4.mpmc_mesh_contention.md)
- **Focus:** Fetch-add ticket reservation, per-slot phases and sequential reader ordering.

### 6.5. Jitter Injection Practice
- **File:** [`tut.6.5.jitter_injection_practice.md`](./tut.6.5.jitter_injection_practice.md)
- **Focus:** Chaos-driven packet drops and duplication for reproducible conduit tests.

## Track 7: Advanced Gateway & Domain Computing

### 7.1. Zero-Copy Protocol Parsing
- **File:** [`tut.7.1.baremetal_parser.md`](./tut.7.1.baremetal_parser.md)
- **Focus:** `baremetal_parser` network buffer views and pipeline integration.

### 7.2. Deterministic Financial Gateways
- **File:** [`tut.7.2.chicago_gateway.md`](./tut.7.2.chicago_gateway.md)
- **Focus:** `chicago_gateway` as a terminal financial routing boundary.

### 7.3. High-Frequency Physics Reactors
- **File:** [`tut.7.3.physics_reactor.md`](./tut.7.3.physics_reactor.md)
- **Focus:** `physics_reactor`, vector-lane state evaluation and engine pulses.

### 7.4. Zero-Copy Networking & Causal Meshes
- **File:** [`tut.7.4.zero_copy_net_theory.md`](./tut.7.4.zero_copy_net_theory.md)
- **Focus:** DPDK/AF_XDP ingress, DMA buffers, SPSC pointer transfer and NUMA locality.

### 7.5. Network Gateway Practice
- **File:** [`tut.7.5.network_gateway_practice.md`](./tut.7.5.network_gateway_practice.md)
- **Focus:** `demux_gateway` binding, packet IDs and direct typed pipeline dispatch.

## Track 8: Timeline Management & String Mechanics

### 8.1. Jitter-Free Timers & Sequencing
- **File:** [`tut.8.1.timeline_management.md`](./tut.8.1.timeline_management.md)
- **Focus:** `timing_wheel`, core-local `sequence_generator` and TSC polling.

### 8.2. Deterministic String Handling
- **File:** [`tut.8.2.deterministic_strings.md`](./tut.8.2.deterministic_strings.md)
- **Focus:** `fixed_string`, `smart_string` and `string_service` formatting.

### 8.3. Distributed Determinism & Epoch Aliasing
- **File:** [`tut.8.3.distributed_determinism_theory.md`](./tut.8.3.distributed_determinism_theory.md)
- **Focus:** Sequencer-assigned epochs, ingress reorder buffering and sequence guards.

### 8.4. Deterministic Replay Practice
- **File:** [`tut.8.4.deterministic_replay_practice.md`](./tut.8.4.deterministic_replay_practice.md)
- **Focus:** `replay_saga` and state reconstruction from journaled network events.

### 8.5. Sub-Nanosecond Timekeeping
- **File:** [`tut.8.5.sub_nanosecond_timekeeping.md`](./tut.8.5.sub_nanosecond_timekeeping.md)
- **Focus:** `__rdtsc()` cycle reads and low-overhead pipeline measurements.

## Supporting Materials

- **File:** [`README.md`](./README.md)
- **Focus:** Tutorial directory overview.

- **File:** [`master_curriculum.md`](./master_curriculum.md)
- **Focus:** Subsystem curriculum, foundations and exercises.

- **File:** [`learning_path.md`](./learning_path.md)
- **Focus:** Beginner-to-expert progression and milestones.

- **File:** [`exercises_solutions.md`](./exercises_solutions.md)
- **Focus:** Practical C++20 exercises covering conduits, sharding, timekeeping and packet reordering.
