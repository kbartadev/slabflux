# SLABFLUX - API Reference

## Architectural Invariants (Critical Path Checklist)
To maintain deterministic `O(1)` performance and system stability, all developers must adhere to these constraints within the hot-path:

* [ ] **Ownership Validation**: Every `make_raw()` call must have a corresponding, deterministic `release()` call. Manual lifecycle management requires rigorous tracking; leaks will silently saturate pool capacity.
* [ ] **Syscall Prohibition**: No system calls (e.g., `log`, `printf`, `mutex`, `file I/O`) are permitted within the hot-path. Use `slabflux::supplemental::async_logger` for I/O.
* [ ] **Thread Affinity**: Threads must be pinned to dedicated CPU cores using `pin_thread` before using `local_pool` or `spsc_ring_conduit` primitives.
* [ ] **False Sharing Prevention**: All hot-path data structures must be decorated with `alignas(64)` to prevent cache-line contention between concurrent threads.
* [ ] **Wait-Free Preference**: Always prefer `spsc_ring_conduit` or `spsc_pool` for Gateway-to-Compute handoffs to avoid the `CAS` overhead inherent in `mpmc` variants.
* [ ] **Memory Alignment**: Ensure all data payload sizes are multiples of 64 bytes to prevent cache-line splitting.
* [ ] **Branch Minimization**: Use `SL_EXPECT_TRUE/FALSE` markers for paths with >99% predictability.

---

## Core Infrastructure (`slabflux::`), (`slabflux::core::`)
The foundational layer providing deterministic `O(1)` memory and event ownership.

| Component | Description |
| :--- | :--- |
| [`slabflux::core::runtime_domain<Events...>`](../include/slabflux/core/runtime_domain.hpp) | Logical container managing typed pools and providing `O(1)` allocation across multiple event types. |
| [`slabflux::core::timing_wheel`](../include/slabflux/core/timing_wheel.hpp) | `O(1)` hashed timing wheel for high-resolution timer events. |
| [`slabflux::core::hardware_topology`](../include/slabflux/core/hardware_topology.hpp) | NUMA-aware physical memory mapping and CPU topology constraints. |
| [`slabflux::core::physical_layout`](../include/slabflux/core/physical_layout.hpp) | Struct layout compiler definitions enforcing L1/L2 spatial locality. |
| [`slabflux::core::pinned_allocator_spsc`](../include/slabflux/core/pinned_allocator_spsc.hpp) | Explicit-lifecycle allocator avoiding OS scheduler intervention. (SPSC) |
| [`slabflux::core::pinned_allocator_mpmc`](../include/slabflux/core/pinned_allocator_mpmc.hpp) | Explicit-lifecycle allocator avoiding OS scheduler intervention. (MPMC) |

---

### SLABFLUX Pool Architecture (`slabflux::core::`)

| Pool Type | Concurrency Model | Synchronization Cost | Recommended Use Case |
| :--- | :--- | :--- | :--- |
| [`local_pool<T, N>`](../include/slabflux/core/local_pool.hpp) | **Thread-Local** | **Near-Zero** | TLS-based. Ideal for NUMA-local tasks pinned to a single socket. |
| [`spsc_pool<T, N>`](../include/slabflux/core/spsc_pool.hpp) | **Wait-Free** | **Minimal** | Inter-thread handoff (Gateway → Compute). Optimized for SPSC rings. |
| [`mpsc_pool<T, N>`](../include/slabflux/core/mpsc_pool.hpp) | **Lock-Free** | **Moderate** | Multi-producer (e.g., NIC queues) feeding a single worker thread. |
| [`mpmc_pool<T, N>`](../include/slabflux/core/mpmc_pool.hpp) | **Lock-Free** | **Highest** | High-contention, many-to-many. Uses sequence-tagged CAS for ABA protection. |
| [`pool<T, N>`](../include/slabflux/core/pool.hpp) | **Lock-Free (Alias)** | **Highest** | **Alias for `mpmc_pool`**. General purpose, but carries CAS overhead. |

---

### SLABFLUX Conduit Architecture (`slabflux::core::`)

| Conduit Type | Concurrency Model | Synchronization Cost | Recommended Use Case |
| :--- | :--- | :--- | :--- |
| [`spsc_ring_conduit<T*, N>`](../include/slabflux/core/spsc_ring_conduit.hpp) | **Wait-Free** | **Minimal** | Core HFT API. Raw buffer access for zero-latency ingress/egress. |
| [`spsc_conduit<T*, N>`](../include/slabflux/core/spsc_conduit.hpp) | **Wait-Free** | **Minimal** | Hardware-ring buffer using C++20 `<bit>` alignment. |
| [`mpmc_sharded_conduit<T, N, Lanes>`](../include/slabflux/core/mpmc_sharded_conduit.hpp) | **Lock-Free (Sharded)** | **Low** | Multi-producer/consumer high-throughput bus with thread-local pop-lane hint and bulk-64 support. |
| [`mpmc_conduit<T*, N>`](../include/slabflux/core/mpmc_conduit.hpp) | **Lock-Free** | **Moderate** | Multi-producer event bus. High-contention routing using sequence-tagging. |
| [`conduit<T*, N>`](../include/slabflux/core/conduit.hpp) | **Lock-Free** | **Moderate** | **Alias for `mpmc_conduit`**. Default architectural interface for multi-threaded dataflow. |

---

## Routing & Logic Flow (`slabflux::core::`)
Micro-latency communication and compile-time execution pipelines.

| Component | Description |
| :--- | :--- |
| [`slabflux::pipeline<Handlers...>`](../include/slabflux/core/pipeline.hpp) | Compile-time event chaining (Matrix Fusion) that eliminates virtual function overhead. |
| [`slabflux::bound_sink<Pipeline, Event>`](../include/slabflux/core/bound_sink.hpp) | Connects a specific pipeline endpoint to a dedicated event type. |
| [`slabflux::round_robin_switch`](../include/slabflux/bridge/round_robin_switch.hpp) | `O(1)` wait-free event sharder (Fan-out) for deterministic load balancing. |
| [`slabflux::round_robin_poller`](../include/slabflux/bridge/round_robin_poller.hpp) | Fair event extractor (Fan-in) for gathering data from multiple sources (e.g., primary/backup feeds). |

---

## Deterministic Compute (`slabflux::compute::`)
Hardware-accelerated computational kernels and execution guards.

| Component | Description |
| :--- | :--- |
| [`error_arbiter`](../include/slabflux/rte/error_arbiter.hpp) | Resiliency logic that quarantines bad events into a lock-free ring instead of crashing. |
| [`avx512_search_backend`](../include/slabflux/compute/simd_engine.hpp) | AVX-512 optimized state container capable of 8-key searches per cycle. |
| [`temporal_guard`](../include/slabflux/compute/temporal_guard.hpp) | In-band cycle-budget enforcer that detects processing stalls via RDTSC. |
| [`intrinsics`](../include/slabflux/hw/intrinsics.hpp) | Platform-agnostic wrappers for SIMD (AVX2/AVX-512), BMI, and cache control. |
| [`path_guard`](../include/slabflux/compute/path_guard.hpp) | Compile-time directives forcing unrolled branches into linear execution limits. |
| [`vector_lane_512`](../include/slabflux/compute/vector_lane_512.hpp) | 512-bit wide explicit hardware data lane mapping. |
| [`vector_lane_engine`](../include/slabflux/compute/vector_lane_engine.hpp) | Data parallel processor mapping sequential algorithms to lane architectures. |
| [`hw::intrinsics`](../include/slabflux/hw/intrinsics.hpp) | Deep silicon mapping for bit-twiddling (`tzcnt`, `bsf`, `clwb`). |

---

## Bridge & State Synchronization (`slabflux::bridge::`)
Asynchronous bridges between non-deterministic layers and the pinned RTE cores.

| Component | Description |
| :--- | :--- |
| [`bridge_sync`](../include/slabflux/bridge/bridge_sync.hpp) | NUMA-local state publisher using Seqlock for consistent world-snapshots. |
| [`authoritative_bridge`](../include/slabflux/bridge/authoritative_bridge.hpp) | Non-blocking "truth" serialization that prevents I/O stalls during NVMe journaling. |

---

## Precision Signal Routing (`slabflux::conduit::`)
Technical signal wrappers and hardware multiplexing.

| Component | Description |
| :--- | :--- |
| [`iron_ring_buffer`](../include/slabflux/bridge/signal_backbone.hpp) | Enhanced SIMD buffer featuring software pre-fetching to hide cache latency. |
| [`sovereign_signal`](../include/slabflux/security/sovereign_signal.hpp) | Envelope providing RDTSC hardware tagging and CRC32 data integrity. |
| [`simd_vector`](../include/slabflux/compute/simd_ring_buffer.hpp) | Hardware-aligned (alignas 32/64 byte) vector signal structure. |
| [`slabflux::net::multicast_egress`](../include/slabflux/net/multicast_egress.hpp) | UDP Multicast broadcaster node for low-latency state replication. |
| [`slabflux::net::delta_broadcaster`](../include/slabflux/net/delta_broadcaster.hpp) | Dispatches sparse bit-diff changes instead of full frames. |
| [`slabflux::net::delta_compressor`](../include/slabflux/net/delta_compressor.hpp) | Hardware-accelerated bit-packing mechanism for delta replication. |
| [`slabflux::net::retransmission_buffer`](../include/slabflux/net/retransmission_buffer.hpp) | O(1) sliding window holding recent frames for loss-recovery logic. |
| [`slabflux::net::nack_handler`](../include/slabflux/net/nack_handler.hpp) | Engine to parse Negative Acknowledgements and fire retransmissions. |
| [`slabflux::net::mesh_router`](../include/slabflux/net/mesh_router.hpp) | Layer 3/4 internal mesh packet switcher. |
| [`slabflux::net::bridge`](../include/slabflux/net/bridge.hpp) | Secure gateway validating external ingress events against deterministic rules. |
| [`slabflux::net::backpressure_monitor`](../include/slabflux/net/backpressure_monitor.hpp) | TCP window scale tracking to throttle egress during network spikes. |

---

## Time, Cluster & Topology
Precision synchronization and distributed system coordination.

| Component | Description |
| :--- | :--- |
| [`time`](../include/slabflux/sys/time.hpp) & `clock_node` | The absolute, drift-corrected internal time source. |
| [`hlc_clock`](../include/slabflux/sys/hlc_clock.hpp) | Hybrid Logical Clock implementation for causal event ordering across the mesh. |
| [`ptp_clock_mapper`](../include/slabflux/sys/ptp_clock_mapper.hpp) | Hardware NIC timestamp-to-system-time mapper. |
| [`clock_steerer`](../include/slabflux/sys/clock_steerer.hpp) | Logic for continuous drift correction of the timeline. |
| [`lsn_heartbeat`](../include/slabflux/sys/lsn_heartbeat.hpp) | Microsecond-precision stall detector for sequence numbers. |
| [`causal_mesh`](../include/slabflux/cluster/causal_mesh.hpp) | Topological mapping defining connected instances. |
| [`causal_header`](../include/slabflux/cluster/causal_mesh.hpp) | Bit-exact header for network events ensuring global causal order. |
| [`mesh_map`](../include/slabflux/sys/mesh_map.hpp) | Wait-free registry for process discovery and IPC shared memory mapping. |
| [`static_topology`](../include/slabflux/sys/static_topology.hpp) | Compile-time hardware specification for ultra-optimized deployments. |
| [`failover_orchestrator`](../include/slabflux/orchestration/failover_orchestrator.hpp) | High-availability state manager for the cluster. |
| [`fused_nexus_node`](../include/slabflux/core/fused_nexus_node.hpp) | Authoritative state anchor preventing split-brain scenarios. |
| [`wire_frame_lsn`](../include/slabflux/core/wire_frame_lsn.hpp) | Unit comprising a network frame payload and its associated LSN sequence number. |
| [`replay_saga`](../include/slabflux/core/replay_saga.hpp) | Specialized cluster-state container for global synchronization. |
| [`cluster_orchestrator`](../include/slabflux/cluster/cluster_orchestrator.hpp) | Central state machine orchestrating network rebinding and node life-cycles. |
| [`slabflux::dist::distributed_mesh_router`](../include/slabflux/dist/distributed_mesh_router.hpp) | IPC/Network routing node ensuring causally consistent delivery. |
| [`slabflux::dist::discovery_beacon`](../include/slabflux/dist/discovery_beacon.hpp) | Multicast presence announcer for auto-forming the cluster nodes. |
| [`slabflux::dist::rdma_fabric`](../include/slabflux/dist/rdma_fabric.hpp) | Remote Direct Memory Access wrapper for sub-microsecond memory sync. |
| [`slabflux::dist::causal_sequencer`](../include/slabflux/dist/causal_sequencer.hpp) | Applies strict happens-before logical ordering to cross-node events. |
| [`slabflux::dist::durable_saga_orchestrator`](../include/slabflux/dist/durable_saga_orchestrator.hpp) | Distributed rollback-enabled two-phase commit manager. |
| [`slabflux::dist::failover_signal`](../include/slabflux/dist/failover_signal.hpp) | Hardware-priority UDP heartbeat ensuring active/passive failovers. |
| [`slabflux::dist::gateway_node`](../include/slabflux/dist/gateway_node.hpp) | Border ingress proxy securing internal node traffic. |
| [`slabflux::dist::node_directory`](../include/slabflux/dist/node_directory.hpp) | Static array mapping logical nodes to physical IPs. |
| [`slabflux::orchestration::distributed_state_matrix`](../include/slabflux/orchestration/distributed_state_matrix.hpp) | Read-only matrix aggregating memory views from multiple machines. |
| [`slabflux::sys::topology_enforcer`](../include/slabflux/sys/topology_enforcer.hpp) | Validation logic enforcing `hwloc` CPU affinities and NUMA restrictions. |
| [`slabflux::sys::topology_scanner`](../include/slabflux/sys/topology_scanner.hpp) | Initialization-time PCI/NUMA interrogator aligning system resources. |

---

## String Services (`slabflux::core::`)
Zero-allocation and chunk-based string management.

| Component | Description |
| :--- | :--- |
| [`fixed_string<N>`](../include/slabflux/core/fixed_string.hpp) | Stack-based, trivially copyable string container. |
| [`smart_string<Cap>`](../include/slabflux/core/smart_string.hpp) | Zero-allocation chunked string alias (`mpmc_smart_string<Cap>`) defined in `global_string_pool.hpp`. |
| [`string_service`](../include/slabflux/core/string_service.hpp) | Lifecycle manager for `smart_string` chunk pools. |
| [`string_chunk`](../include/slabflux/core/string_chunk.hpp) | Backend node structure representing a strictly-sized fragment of a `smart_string`. |
| [`global_string_pool`](../include/slabflux/core/global_string_pool.hpp) | System-wide, thread-local aware lock-free allocator for string chunks. |

---

## Transport, I/O & Persistence
Linux-native zero-syscall I/O and protocol parsing.

| Component | Description |
| :--- | :--- |
| [`io_uring_ingress` (`uring_ingress.hpp`)](../include/slabflux/io/uring_ingress.hpp) | High-performance Linux-native zero-syscall I/O loop. |
| [`io_uring_durable_journal`](../include/slabflux/io/io_uring_durable_journal.hpp) | Asynchronous write-ahead logging (WAL) for system state. |
| [`network_conduit`](../include/slabflux/core/network_conduit.hpp) | TCP-based conduit operating via `bind_socket` and `poll_tx/rx`. |
| [`matrix_nexus`](../include/slabflux/hft/matrix_nexus.hpp) | Protocol-agnostic entry point binding network data directly to the logical core. |
| [`http_request_event`](../include/slabflux/transport/http.hpp) | 64-byte aligned HTTP event with AVX2 buffer. |
| [`http_parser`](../include/slabflux/transport/http.hpp) | `O(1)` AVX2-accelerated request parser. |
| [`slabflux::io::af_xdp_ingress`](../include/slabflux/io/af_xdp_ingress.hpp) | Linux AF_XDP socket wrapper for kernel-bypass packet reception. |
| [`slabflux::io::baremetal_egress`](../include/slabflux/io/baremetal_egress.hpp) | Raw socket/NIC driver interface for minimal latency transmission logic. |
| [`slabflux::transport::baremetal_parser`](../include/slabflux/transport/baremetal_parser.hpp) | Fused AVX-512 / AVX2 zero-copy HTTP/1.1 parser (`~19 ns/req`, `8.58 GiB/s`). |
| [`slabflux::io::header_parser`](../include/slabflux/io/header_parser.hpp) | High-speed SIMD token scanner for plain-text protocol dissection. |
| [`slabflux::io::mirrored_journal`](../include/slabflux/io/mirrored_journal.hpp) | Dual-NVMe logic ensuring fault-tolerance across mirrored RAID blocks. |
| [`slabflux::io::egress`](../include/slabflux/io/egress.hpp) | Single-threaded egress loop monopolizing a dedicated core for TCP flushes. |
| [`slabflux::io::stack`](../include/slabflux/io/stack.hpp) | Bare-metal TCP/IP stack implementation bypassing the OS completely. |
| [`slabflux::io::wire_latency_monitor`](../include/slabflux/io/wire_latency_monitor.hpp) | Analyzer comparing NIC hardware PTP timestamps against software arrival. |
| [`slabflux::storage::durable_journal`](../include/slabflux/io/durable_journal.hpp) | Backing interface for zero-copy, append-only WAL to NVMe block devices. |
| [`slabflux::storage::durable_sink`](../include/slabflux/storage/durable_sink.hpp) | O_DIRECT logical consumer for persistence data. |
| [`slabflux::storage::durable_source`](../include/slabflux/storage/durable_source.hpp) | High-speed file reader loading historical data for Replay. |
| [`slabflux::storage::durable_storage`](../include/slabflux/storage/durable_storage.hpp) | Manager organizing raw NVMe block layouts. |
| [`slabflux::hft::zero_copy_egress`](../include/slabflux/hft/zero_copy_egress.hpp) | Direct DMA memory mapping construct for outgoing market orders. |
| [`slabflux::hft::stall_free_nexus`](../include/slabflux/hft/stall_free_nexus.hpp) | Busy-polling network ingress loop designed to completely monopolize the CPU. |
| [`slabflux::hft::matrix_nexus`](../include/slabflux/hft/matrix_nexus.hpp) | Multi-cast receiver dropping packets directly into thread-local pools without locks. |
| [`slabflux::net::server_ingress`](../include/slabflux/net/server_ingress.hpp) | Abstract handler orchestrating client TCP socket acceptance. |
| [`slabflux::net::network_replicator`](../include/slabflux/net/network_replicator.hpp) | Node pushing synchronized states out to connected passive readers. |
| [`slabflux::net::nexus_connector`](../include/slabflux/net/nexus_connector.hpp) | Ties hardware Ingress events to the internal logical mesh network. |
| [`slabflux::net::snapshot_sync`](../include/slabflux/net/snapshot_sync.hpp) | Point-to-point mass memory transfer logic for booting new nodes. |
| [`slabflux::net::uring_ingress_stream`](../include/slabflux/io/uring_ingress_stream.hpp) | `io_uring` tuned specifically for SQPOLL and fixed buffers in the net stack. |
| [`slabflux::transport::http`](../include/slabflux/transport/http.hpp) | Main HTTP definitions and structural schemas. |
| [`slabflux::transport::http_avx`](../include/slabflux/transport/http_avx.hpp) | Specialized SIMD pipeline exclusively for microsecond REST APIs. |

---

## Hardware Telemetry & Silicon Guards (`slabflux::core::`)
Low-level monitoring and system-wide isolation mechanisms.

| Component | Description |
| :--- | :--- |
| [`chip_telemetry`](../include/slabflux/core/chip_telemetry.hpp) | Collector for hardware-level arrival and processing statistics. |
| [`stack_guard`](../include/slabflux/sys/stack_guard.hpp) | Pre-faulting mechanism for stack memory to avoid runtime page faults. |
| [`fpu_shield`](../include/slabflux/sys/fpu_shield.hpp) | Logic for "engaging" and warming up FPU/SIMD registers. |
| [`backpressure_valve`](../include/slabflux/core/backpressure_valve.hpp) | Deterministic flow regulator monitoring the LSN horizon. |
| [`integrity_seal`](../include/slabflux/integrity_seal.hpp) | Hardware-level memory encryption and CRC32 validation interface. |
| [`integrity_guard`](../include/slabflux/core/integrity_guard.hpp) | Magic-number boundary definitions generating faults on memory overruns. |
| [`integrity_validator`](../include/slabflux/core/integrity_validator.hpp) | Verifier blocking pipeline continuation if memory corruptions are detected. |
| [`sys::hardware_telemetry`](../include/slabflux/sys/hardware_telemetry.hpp) | Direct reader for Performance Monitoring Counters (PMC). |
| [`sys::lbr_analyzer`](../include/slabflux/sys/lbr_analyzer.hpp) | Zero-overhead hardware tracer utilizing Last Branch Records. |
| [`sys::smi_monitor`](../include/slabflux/sys/smi_monitor.hpp) | OS-invisible latency detector for System Management Interrupts. |
| [`sys::msr_silencer`](../include/slabflux/sys/msr_silencer.hpp) | Model Specific Register tuner for CPU frequency/power control. |
| [`sys::ecc_monitor`](../include/slabflux/sys/ecc_monitor.hpp) | Tracker for memory degradation and ECC corrections. |
| [`sys::mce_listener`](../include/slabflux/sys/mce_listener.hpp) | Emergency handler for Machine Check Exceptions. |
| [`sys::cache_partitioner`](../include/slabflux/sys/cache_partitioner.hpp) | API for Intel CAT (Cache Allocation Technology). |
| [`sys::power_governor`](../include/slabflux/sys/power_governor.hpp) | Controller for CPU C-states and P-states. |
| [`sys::isa_guard`](../include/slabflux/sys/isa_guard.hpp) | CPUID-based instruction set validator. |
| [`sys::layout_guard`](../include/slabflux/sys/layout_guard.hpp) | Compile-time cache-line alignment and memory layout verifier. |
| [`sys::pcie_aer_guard`](../include/slabflux/sys/pcie_aer_guard.hpp) | Monitor for PCIe Advanced Error Reporting. |
| [`sys::signal_shield`](../include/slabflux/sys/signal_shield.hpp) | POSIX signal masker and deterministic translator. |
| [`sys::slab_scrubber`](../include/slabflux/sys/slab_scrubber.hpp) | Background deterministic memory zeroing service. |
| [`rte::ignition_manifest`](../include/slabflux/rte/ignition_manifest.hpp) | Physical environment validation protocol (cores, memory, priorities). |
| [`core::buffer_flush`](../include/slabflux/core/buffer_flush.hpp) | Cache-line optimized forced memory flushing utilities (`CLFLUSHOPT`/`CLWB`). |
| [`core::cache_shield`](../include/slabflux/core/cache_shield.hpp) | L1/L2 cache partitioning boundary definition to prevent eviction. |
| [`sys::thermal_guard`](../include/slabflux/sys/thermal_guard.hpp) | Hardware throttling detectors triggering alarms on extreme die temperatures. |
| [`sys::thermal_soak`](../include/slabflux/sys/thermal_soak.hpp) | Initial CPU spinner forcing frequencies to maximum before execution. |
| [`sys::watchdog_shield`](../include/slabflux/sys/watchdog_shield.hpp) | OS watchdog (`/dev/watchdog`) feeder running pinned on isolated utility cores. |
| [`core::board_monitor`](../include/slabflux/sys/board_monitor.hpp) | Cross-node telemetry aggregator evaluating cluster-wide hardware health. |
| [`core::deterministic_policer`](../include/slabflux/core/deterministic_policer.hpp) | Hardware-aligned token bucket rate limiter dropping excess packets. |
| [`core::hole_puncher`](../include/slabflux/core/hole_puncher.hpp) | O(1) sequence gap analyzer waiting for missing logic frames. |
| [`core::hot_path_alignment`](../include/slabflux/core/hot_path_alignment.hpp) | Macro directives aligning instructions explicitly to physical I-Cache boundaries. |
| [`core::instruction_shield`](../include/slabflux/core/instruction_shield.hpp) | Defines explicit sections to prevent kernel swapping of logic blocks. |
| [`core::liveness_watchdog`](../include/slabflux/sys/liveness_watchdog.hpp) | Internal timeline monitor generating PANICs on stalled processors. |
| [`core::speculative_guard`](../include/slabflux/core/speculative_guard.hpp) | Execution fencing mechanisms mitigating speculative branching exploits. |
| [`core::symbol_guard`](../include/slabflux/core/symbol_guard.hpp) | Verification ensuring forbidden shared libraries (e.g. glibc) are not linked. |
| [`sys::alignment_checks`](../include/slabflux/sys/alignment_checks.hpp) | C++ constraints terminating builds if padding assumptions break. |
| [`sys::audit_ledger`](../include/slabflux/sys/audit_ledger.hpp) | Append-only non-blocking diagnostic memory region for internal fault tracking. |
| [`sys::binary_seal`](../include/slabflux/sys/binary_seal.hpp) | Locks executables into RAM (`mlockall`) and verifies signatures. |
| [`sys::blackbox_recorder`](../include/slabflux/sys/blackbox_recorder.hpp) | Circular flight-data memory writing hardware exceptions to disk. |
| [`sys::entropy_anchor`](../include/slabflux/sys/entropy_anchor.hpp) | CPU hardware seed collector (`RDRAND`) feeding logic generators. |
| [`sys::heartbeat_monitor`](../include/slabflux/sys/heartbeat_monitor.hpp) | Thread stall verifier confirming pipeline continuation. |
| [`sys::pps_latch`](../include/slabflux/sys/pps_latch.hpp) | NIC/Hardware pulse-per-second syncer aligning machine time. |
| [`sys::entropy`](../include/slabflux/sys/entropy.hpp) | Highly robust, cryptographically sound pool avoiding OS entropy starving. |
| [`sys::state_migrator`](../include/slabflux/sys/state_migrator.hpp) | Moves logic blocks physically across NUMA boundaries in response to latency. |
| [`sys::telemetry_node`](../include/slabflux/sys/telemetry_node.hpp) | SPSC-driven background compiler of statistical hardware events. |
| [`sys::tick_event`](../include/slabflux/sys/tick_event.hpp) | The fundamental structural engine beat that drives all logic blocks. |
| [`sys::tier_guard`](../include/slabflux/sys/tier_guard.hpp) | Compile-time verifier ensuring architecture layers don't access banned data. |
| [`sys::tpm_attestor`](../include/slabflux/sys/tpm_attestor.hpp) | Hardware interface generating cryptographic proofs of valid software boot. |
| [`sys::uncore_lock`](../include/slabflux/sys/uncore_lock.hpp) | Forces Intel Uncore/Ring-bus frequencies to absolute maximums. |
| [`rte::jitter_audit`](../include/slabflux/rte/jitter_audit.hpp) | Calculates system noise post-ignition to ensure stable C-States. |

---

## Main Execution & Control

| Component | Description |
| :--- | :--- |
| [`slabflux::core::core`](../include/slabflux/core.hpp) | Master orchestrator for boot sequence, thread pinning, and resource claiming. |
| [`slabflux::core::immutable_config`](../include/slabflux/sys/immutable_config.hpp) & `config_bridge` | Sealed, O(1) configuration registry. |
| [`slabflux::core::schema`](../include/slabflux/sys/schema.hpp) | Static typing for configuration and cluster state layout. |
| [`slabflux::core::stack`](../include/slabflux/core/stack.hpp) | Deterministic, pre-faulted custom call stack environment for handlers. |
| [`slabflux::core::sf_node_ctx`](../include/slabflux/core/sf_node_ctx.hpp) | Context tracking Logical Sequence Numbers and commit points per thread. |
| [`slabflux::core::static_config`](../include/slabflux/core/static_config.hpp) | Compile-time environment configuration parser. |
| [`slabflux::core::hotpatch_bridge`](../include/slabflux/bridge/hotpatch_bridge.hpp) | Instruction-level code swapper for zero-downtime hot logic replacement. |
| [`slabflux::workflow::state_machine`](../include/slabflux/workflow/state_machine.hpp) | Zero-allocation, transition-table based deterministic state machine framework. |
| [`slabflux::workflow::saga`](../include/slabflux/workflow/saga.hpp) | Engine coordinating deterministic, multi-stage state compensations. |
| [`slabflux::logic::logic`](../include/slabflux/logic/logic.hpp) | Core handler integrating domain behavior models. |
| [`slabflux::oracle::oracle`](../include/slabflux/oracle/oracle.hpp) | Logic unit resolving external facts deterministically into the mesh. |
| [`slabflux::platform::os`](../include/slabflux/platform/os.hpp) | Core wrapper standardizing platform features across execution nodes. |
| [`slabflux::platform::fabric`](../include/slabflux/platform/fabric.hpp) | Cross-process execution environment integration setup. |
| [`slabflux::platform::speculative_consensus`](../include/slabflux/platform/speculative_consensus.hpp) | Protocol confirming cluster logic agreements ahead of physical ticks. |
| [`slabflux::rte::environment`](../include/slabflux/rte/environment.hpp) | Complete standalone namespace wrapper executing the event loop. |
| [`slabflux::rte::fractal_node`](../include/slabflux/rte/fractal_node.hpp) | Concept object allowing whole environments to run as nested handlers. |
| [`slabflux::rte::exit`](../include/slabflux/rte/exit.hpp) | Methodical teardown process flushing logs and releasing memory locks. |
| [`slabflux::runtime::node_runtime`](../include/slabflux/runtime/node_runtime.hpp) | Process encapsulator managing thread lifetimes and topology binds. |
| [`slabflux::security::aes_gcm_hardware`](../include/slabflux/security/aes_gcm_hardware.hpp) | Hardware VAES + VPCLMULQDQ AES-128-GCM with cached `H^1..H^32` table (`26.7–27.8 GiB/s`, RFC 8446). |
| [`slabflux::security::sha256_hardware`](../include/slabflux/security/sha256_hardware.hpp) | Register-resident SHA-NI SHA-256 (`compress_blocks`, `compress_block`, `finalize`). |
| [`slabflux::security::secure_ingress`](../include/slabflux/security/secure_ingress.hpp) | Payload screening against DDOS boundaries before queue placement (requires optional `libsodium`). |
| [`slabflux::security::judge`](../include/slabflux/security/judge.hpp) | Rule engine banning external IPs at the hardware kernel-bypass level. |
| [`slabflux::supplemental::async_logger`](../include/slabflux/supplemental/async_logger.hpp) | Zero-lock logging pushing char blocks to disk threads. |
| [`slabflux::supplemental::blaster_node`](../include/slabflux/supplemental/blaster_node.hpp) | Synthetic load injector executing peak throughput tests. |
| [`slabflux::supplemental::chaos_engine`](../include/slabflux/supplemental/chaos_engine.hpp) | Framework intentionally breaking state to test orchestration failovers. |
| [`slabflux::test::chaos_injector`](../include/slabflux/test/chaos_injector.hpp) | In-loop corruptor utilized strictly during QA verification. |
| [`slabflux::supplemental::environment`](../include/slabflux/supplemental/environment.hpp) | Helper encapsulator launching background non-hot-path components. |
| [`slabflux::supplemental::load_generator`](../include/slabflux/supplemental/load_generator.hpp) | Fills memory arrays with arbitrary data to force L3 cache stress. |
| [`slabflux::supplemental::telemetry`](../include/slabflux/supplemental/telemetry.hpp) | Wait-free aggregator accumulating counts with explicit false-sharing padding. |
| [`slabflux::supplemental::telemetry_gateway`](../include/slabflux/supplemental/telemetry_gateway.hpp) | Endpoint bridging raw node stats to unified graphing endpoints. |

## Technical Macros & Annotations

* `SLAB_FORCE_INLINE`: Forced inlining for instruction stream integrity.
* `SLAB_HOT` / `SLAB_COLD`: Path annotations for compiler-level physical code layout.
* `SLAB_LEAF`: Indicates a terminal node function that cannot call back into the RTE core.
* `SLAB_PURE`: Annotation for side-effect-free deterministic computation.
* `SLAB_FLATTEN`: Transforms an entire call tree into a single linear instruction block.
* `SLAB_FLAT_PATH`: Forces loop unrolling and suppresses vectorization for jitter-free execution.
* `SL_EXPECT_TRUE` / `SL_EXPECT_FALSE`: Hardware branch prediction hints.

## OS Isolation Scripts (`/scripts/`)

Before launching the C++ runtime environment, these scripts enforce hardware‑level isolation.

* `bandwidth_enforcer.sh`: Memory bandwidth limiter (Intel MBA) and bandwidth monitor.
* `bus_lock_guard.sh`: Hardware bus‑lock protection and atomic‑operation supervision.
* `cache_partitioner.sh`: Intel CAT (Cache Allocation Technology) configurator and L3 cache locker.
* `interrupt_lock.sh`: Physical hardware interrupt pinning and lockdown.
* `jitter_shield.sh`: Comprehensive operating‑system noise (OS jitter) suppression suite.
* `nic_flow_director.sh`: Network interface card (NIC) flow‑director routing to dedicated cores.
* `pcie_latency_shield.sh`: PCIe ASPM disabler and bus bandwidth tuner (MPS/MRRS).
* `rcu_isolation.sh`: IRQ and RCU callback migration to housekeeping cores.
* `shield_cores.sh`: CPU isolation, cgroup and cpuset partitioner.
* `silicon_priority.sh`: Uncore and ring‑bus frequency pinning, C‑state disabler.
* `init.sh`: Master initialization bootstrapper and environment validator.
* `tdx_seal.sh`: Intel TDX hardware memory‑encryption activator.
* `vfio_shield.sh`: I/O virtualization (SR‑IOV/VFIO) isolation and resource protection.
---

## Complete Source-Tree Header Index (`399` Headers, `32` Modules)

Generated directly from `include/slabflux/` — every header links directly to its source file.

| Module | Count | Headers |
| :--- | ---: | :--- |
| `(root)` | 4 | [`core.hpp`](../include/slabflux/core.hpp), [`integrity_seal.hpp`](../include/slabflux/integrity_seal.hpp), [`meta.hpp`](../include/slabflux/meta.hpp), [`sovereign_core.hpp`](../include/slabflux/sovereign_core.hpp) |
| `ai` | 2 | [`ai/cognitive_stimulus.hpp`](../include/slabflux/ai/cognitive_stimulus.hpp), [`ai/deterministic_ai_core.hpp`](../include/slabflux/ai/deterministic_ai_core.hpp) |
| `automation` | 5 | [`automation/detail/conduit_proxy.hpp`](../include/slabflux/automation/detail/conduit_proxy.hpp), [`automation/fused_network_pipeline.hpp`](../include/slabflux/automation/fused_network_pipeline.hpp), [`automation/tensor_binding.hpp`](../include/slabflux/automation/tensor_binding.hpp), [`automation/tensor_binding_base.hpp`](../include/slabflux/automation/tensor_binding_base.hpp), [`automation/tensor_node.hpp`](../include/slabflux/automation/tensor_node.hpp) |
| `bridge` | 12 | [`bridge/authoritative_bridge.hpp`](../include/slabflux/bridge/authoritative_bridge.hpp), [`bridge/bridge_sync.hpp`](../include/slabflux/bridge/bridge_sync.hpp), [`bridge/conduit_primitives.hpp`](../include/slabflux/bridge/conduit_primitives.hpp), [`bridge/engine_pulse.hpp`](../include/slabflux/bridge/engine_pulse.hpp), [`bridge/hotpatch_bridge.hpp`](../include/slabflux/bridge/hotpatch_bridge.hpp), [`bridge/nanoscope_bridge.hpp`](../include/slabflux/bridge/nanoscope_bridge.hpp), [`bridge/pipeline.hpp`](../include/slabflux/bridge/pipeline.hpp), [`bridge/round_robin_poller.hpp`](../include/slabflux/bridge/round_robin_poller.hpp), [`bridge/round_robin_switch.hpp`](../include/slabflux/bridge/round_robin_switch.hpp), [`bridge/shared_state_buffer.hpp`](../include/slabflux/bridge/shared_state_buffer.hpp), [`bridge/shm_bridge.hpp`](../include/slabflux/bridge/shm_bridge.hpp), [`bridge/signal_backbone.hpp`](../include/slabflux/bridge/signal_backbone.hpp) |
| `cluster` | 2 | [`cluster/causal_mesh.hpp`](../include/slabflux/cluster/causal_mesh.hpp), [`cluster/cluster_orchestrator.hpp`](../include/slabflux/cluster/cluster_orchestrator.hpp) |
| `compute` | 25 | [`compute/axiomatic_vector.hpp`](../include/slabflux/compute/axiomatic_vector.hpp), [`compute/divergence_analyzer.hpp`](../include/slabflux/compute/divergence_analyzer.hpp), [`compute/engine.hpp`](../include/slabflux/compute/engine.hpp), [`compute/ilp_shadowed_executor.hpp`](../include/slabflux/compute/ilp_shadowed_executor.hpp), [`compute/kernels.hpp`](../include/slabflux/compute/kernels.hpp), [`compute/mathematical_policies.hpp`](../include/slabflux/compute/mathematical_policies.hpp), [`compute/mdl_state_array.hpp`](../include/slabflux/compute/mdl_state_array.hpp), [`compute/no_recursion_check.hpp`](../include/slabflux/compute/no_recursion_check.hpp), [`compute/numerical_sanitizer.hpp`](../include/slabflux/compute/numerical_sanitizer.hpp), [`compute/path_guard.hpp`](../include/slabflux/compute/path_guard.hpp), [`compute/physics_reactor.hpp`](../include/slabflux/compute/physics_reactor.hpp), [`compute/replay_manager.hpp`](../include/slabflux/compute/replay_manager.hpp), [`compute/replay_validator.hpp`](../include/slabflux/compute/replay_validator.hpp), [`compute/reproducible_random.hpp`](../include/slabflux/compute/reproducible_random.hpp), [`compute/simd_engine.hpp`](../include/slabflux/compute/simd_engine.hpp), [`compute/simd_invariant_guard.hpp`](../include/slabflux/compute/simd_invariant_guard.hpp), [`compute/simd_ring_buffer.hpp`](../include/slabflux/compute/simd_ring_buffer.hpp), [`compute/snapshot_engine.hpp`](../include/slabflux/compute/snapshot_engine.hpp), [`compute/sovereign_signal.hpp`](../include/slabflux/compute/sovereign_signal.hpp), [`compute/state_observer.hpp`](../include/slabflux/compute/state_observer.hpp), [`compute/temporal_guard.hpp`](../include/slabflux/compute/temporal_guard.hpp), [`compute/timing_invariant.hpp`](../include/slabflux/compute/timing_invariant.hpp), [`compute/vector_lane_256.hpp`](../include/slabflux/compute/vector_lane_256.hpp), [`compute/vector_lane_512.hpp`](../include/slabflux/compute/vector_lane_512.hpp), [`compute/vector_lane_engine.hpp`](../include/slabflux/compute/vector_lane_engine.hpp) |
| `core` | 93 | [`core/alignment_checks.hpp`](../include/slabflux/core/alignment_checks.hpp), [`core/asymmetric_dispersion_queue.hpp`](../include/slabflux/core/asymmetric_dispersion_queue.hpp), [`core/backpressure_valve.hpp`](../include/slabflux/core/backpressure_valve.hpp), [`core/bound_sink.hpp`](../include/slabflux/core/bound_sink.hpp), [`core/buffer_flush.hpp`](../include/slabflux/core/buffer_flush.hpp), [`core/cache_shield.hpp`](../include/slabflux/core/cache_shield.hpp), [`core/causal_entity.hpp`](../include/slabflux/core/causal_entity.hpp), [`core/chip_genesis.hpp`](../include/slabflux/core/chip_genesis.hpp), [`core/chip_telemetry.hpp`](../include/slabflux/core/chip_telemetry.hpp), [`core/conduit.hpp`](../include/slabflux/core/conduit.hpp), [`core/context.hpp`](../include/slabflux/core/context.hpp), [`core/context_vault.hpp`](../include/slabflux/core/context_vault.hpp), [`core/cross_orthogonal_queue.hpp`](../include/slabflux/core/cross_orthogonal_queue.hpp), [`core/demuxer.hpp`](../include/slabflux/core/demuxer.hpp), [`core/deterministic_policer.hpp`](../include/slabflux/core/deterministic_policer.hpp), [`core/diffusion_matrix_conduit.hpp`](../include/slabflux/core/diffusion_matrix_conduit.hpp), [`core/ebr_reclamation_queue.hpp`](../include/slabflux/core/ebr_reclamation_queue.hpp), [`core/endian.hpp`](../include/slabflux/core/endian.hpp), [`core/entity_slab.hpp`](../include/slabflux/core/entity_slab.hpp), [`core/epoch_manager.hpp`](../include/slabflux/core/epoch_manager.hpp), [`core/eternal_memory.hpp`](../include/slabflux/core/eternal_memory.hpp), [`core/event_gateway.hpp`](../include/slabflux/core/event_gateway.hpp), [`core/event_guard.hpp`](../include/slabflux/core/event_guard.hpp), [`core/fixed_string.hpp`](../include/slabflux/core/fixed_string.hpp), [`core/fused_nexus_node.hpp`](../include/slabflux/core/fused_nexus_node.hpp), [`core/global_string_pool.hpp`](../include/slabflux/core/global_string_pool.hpp), [`core/hardware_barrier.hpp`](../include/slabflux/core/hardware_barrier.hpp), [`core/hardware_topology.hpp`](../include/slabflux/core/hardware_topology.hpp), [`core/hole_puncher.hpp`](../include/slabflux/core/hole_puncher.hpp), [`core/hot_path_alignment.hpp`](../include/slabflux/core/hot_path_alignment.hpp), [`core/hugepage_allocator.hpp`](../include/slabflux/core/hugepage_allocator.hpp), [`core/instruction_shield.hpp`](../include/slabflux/core/instruction_shield.hpp), [`core/integrity_guard.hpp`](../include/slabflux/core/integrity_guard.hpp), [`core/integrity_validator.hpp`](../include/slabflux/core/integrity_validator.hpp), [`core/local_pool.hpp`](../include/slabflux/core/local_pool.hpp), [`core/managed_data.hpp`](../include/slabflux/core/managed_data.hpp), [`core/memory.hpp`](../include/slabflux/core/memory.hpp), [`core/memory_topology.hpp`](../include/slabflux/core/memory_topology.hpp), [`core/meta.hpp`](../include/slabflux/core/meta.hpp), [`core/mpmc_conduit.hpp`](../include/slabflux/core/mpmc_conduit.hpp), [`core/mpmc_hybrid_pool.hpp`](../include/slabflux/core/mpmc_hybrid_pool.hpp), [`core/mpmc_matrix_conduit.hpp`](../include/slabflux/core/mpmc_matrix_conduit.hpp), [`core/mpmc_pool.hpp`](../include/slabflux/core/mpmc_pool.hpp), [`core/mpmc_sharded_conduit.hpp`](../include/slabflux/core/mpmc_sharded_conduit.hpp), [`core/mpsc_hybrid_pool.hpp`](../include/slabflux/core/mpsc_hybrid_pool.hpp), [`core/mpsc_pool.hpp`](../include/slabflux/core/mpsc_pool.hpp), [`core/network_conduit.hpp`](../include/slabflux/core/network_conduit.hpp), [`core/non_temporal_writer.hpp`](../include/slabflux/core/non_temporal_writer.hpp), [`core/offset_ptr.hpp`](../include/slabflux/core/offset_ptr.hpp), [`core/ordered_diffusion_conduit.hpp`](../include/slabflux/core/ordered_diffusion_conduit.hpp), [`core/orthogonal_manifold.hpp`](../include/slabflux/core/orthogonal_manifold.hpp), [`core/parity_verifier.hpp`](../include/slabflux/core/parity_verifier.hpp), [`core/pendulum_spsc_conduit.hpp`](../include/slabflux/core/pendulum_spsc_conduit.hpp), [`core/physical_layout.hpp`](../include/slabflux/core/physical_layout.hpp), [`core/physics.hpp`](../include/slabflux/core/physics.hpp), [`core/pinned_allocator_isolated.hpp`](../include/slabflux/core/pinned_allocator_isolated.hpp), [`core/pinned_allocator_mpmc.hpp`](../include/slabflux/core/pinned_allocator_mpmc.hpp), [`core/pinned_allocator_spsc.hpp`](../include/slabflux/core/pinned_allocator_spsc.hpp), [`core/pipeline.hpp`](../include/slabflux/core/pipeline.hpp), [`core/pipeline_lane.hpp`](../include/slabflux/core/pipeline_lane.hpp), [`core/pool.hpp`](../include/slabflux/core/pool.hpp), [`core/prefetch_orchestrator.hpp`](../include/slabflux/core/prefetch_orchestrator.hpp), [`core/rank_aware_allocator.hpp`](../include/slabflux/core/rank_aware_allocator.hpp), [`core/replay_saga.hpp`](../include/slabflux/core/replay_saga.hpp), [`core/router.hpp`](../include/slabflux/core/router.hpp), [`core/runtime_domain.hpp`](../include/slabflux/core/runtime_domain.hpp), [`core/scoped_ptr.hpp`](../include/slabflux/core/scoped_ptr.hpp), [`core/sequence_generator.hpp`](../include/slabflux/core/sequence_generator.hpp), [`core/sf_node_ctx.hpp`](../include/slabflux/core/sf_node_ctx.hpp), [`core/simd_engine.hpp`](../include/slabflux/core/simd_engine.hpp), [`core/slab_allocator.hpp`](../include/slabflux/core/slab_allocator.hpp), [`core/smart_string.hpp`](../include/slabflux/core/smart_string.hpp), [`core/snapshot_engine.hpp`](../include/slabflux/core/snapshot_engine.hpp), [`core/snapshot_manager.hpp`](../include/slabflux/core/snapshot_manager.hpp), [`core/sovereign_core.hpp`](../include/slabflux/core/sovereign_core.hpp), [`core/spatial_diffusion_conduit.hpp`](../include/slabflux/core/spatial_diffusion_conduit.hpp), [`core/speculative_guard.hpp`](../include/slabflux/core/speculative_guard.hpp), [`core/spsc_conduit.hpp`](../include/slabflux/core/spsc_conduit.hpp), [`core/spsc_diffusion_conduit.hpp`](../include/slabflux/core/spsc_diffusion_conduit.hpp), [`core/spsc_pool.hpp`](../include/slabflux/core/spsc_pool.hpp), [`core/spsc_ring_conduit.hpp`](../include/slabflux/core/spsc_ring_conduit.hpp), [`core/spsc_ring_pool.hpp`](../include/slabflux/core/spsc_ring_pool.hpp), [`core/stack.hpp`](../include/slabflux/core/stack.hpp), [`core/static_config.hpp`](../include/slabflux/core/static_config.hpp), [`core/string_chunk.hpp`](../include/slabflux/core/string_chunk.hpp), [`core/string_service.hpp`](../include/slabflux/core/string_service.hpp), [`core/symbol_guard.hpp`](../include/slabflux/core/symbol_guard.hpp), [`core/thread_context.hpp`](../include/slabflux/core/thread_context.hpp), [`core/timing_wheel.hpp`](../include/slabflux/core/timing_wheel.hpp), [`core/tlb_warmup.hpp`](../include/slabflux/core/tlb_warmup.hpp), [`core/topology_traits.hpp`](../include/slabflux/core/topology_traits.hpp), [`core/validation_pool.hpp`](../include/slabflux/core/validation_pool.hpp), [`core/wire_frame_lsn.hpp`](../include/slabflux/core/wire_frame_lsn.hpp) |
| `debug` | 1 | [`debug/replay_validator.hpp`](../include/slabflux/debug/replay_validator.hpp) |
| `dist` | 8 | [`dist/causal_sequencer.hpp`](../include/slabflux/dist/causal_sequencer.hpp), [`dist/discovery_beacon.hpp`](../include/slabflux/dist/discovery_beacon.hpp), [`dist/distributed_mesh_router.hpp`](../include/slabflux/dist/distributed_mesh_router.hpp), [`dist/durable_saga_orchestrator.hpp`](../include/slabflux/dist/durable_saga_orchestrator.hpp), [`dist/failover_signal.hpp`](../include/slabflux/dist/failover_signal.hpp), [`dist/gateway_node.hpp`](../include/slabflux/dist/gateway_node.hpp), [`dist/node_directory.hpp`](../include/slabflux/dist/node_directory.hpp), [`dist/rdma_fabric.hpp`](../include/slabflux/dist/rdma_fabric.hpp) |
| `domain` | 2 | [`domain/causal_backbone.hpp`](../include/slabflux/domain/causal_backbone.hpp), [`domain/moe_spark.hpp`](../include/slabflux/domain/moe_spark.hpp) |
| `hft` | 10 | [`hft/cognitive_synapse.hpp`](../include/slabflux/hft/cognitive_synapse.hpp), [`hft/drop_copy_ledger.hpp`](../include/slabflux/hft/drop_copy_ledger.hpp), [`hft/fix_codec.hpp`](../include/slabflux/hft/fix_codec.hpp), [`hft/itch_ouch_codec.hpp`](../include/slabflux/hft/itch_ouch_codec.hpp), [`hft/limit_order_book.hpp`](../include/slabflux/hft/limit_order_book.hpp), [`hft/matrix_nexus.hpp`](../include/slabflux/hft/matrix_nexus.hpp), [`hft/mold_soup_codec.hpp`](../include/slabflux/hft/mold_soup_codec.hpp), [`hft/pre_trade_risk.hpp`](../include/slabflux/hft/pre_trade_risk.hpp), [`hft/stall_free_nexus.hpp`](../include/slabflux/hft/stall_free_nexus.hpp), [`hft/zero_copy_egress.hpp`](../include/slabflux/hft/zero_copy_egress.hpp) |
| `hw` | 5 | [`hw/evaluating_cell.hpp`](../include/slabflux/hw/evaluating_cell.hpp), [`hw/fpga_offload.hpp`](../include/slabflux/hw/fpga_offload.hpp), [`hw/intrinsics.hpp`](../include/slabflux/hw/intrinsics.hpp), [`hw/isomorphic_matrix_bridge.hpp`](../include/slabflux/hw/isomorphic_matrix_bridge.hpp), [`hw/spin_backoff.hpp`](../include/slabflux/hw/spin_backoff.hpp) |
| `io` | 40 | [`io/af_xdp_ingress.hpp`](../include/slabflux/io/af_xdp_ingress.hpp), [`io/baremetal_egress.hpp`](../include/slabflux/io/baremetal_egress.hpp), [`io/dpdk_duplex.hpp`](../include/slabflux/io/dpdk_duplex.hpp), [`io/dpdk_egress.hpp`](../include/slabflux/io/dpdk_egress.hpp), [`io/dpdk_ingress.hpp`](../include/slabflux/io/dpdk_ingress.hpp), [`io/durable_journal.hpp`](../include/slabflux/io/durable_journal.hpp), [`io/durable_ring_journal.hpp`](../include/slabflux/io/durable_ring_journal.hpp), [`io/egress.hpp`](../include/slabflux/io/egress.hpp), [`io/hardware_shaper.hpp`](../include/slabflux/io/hardware_shaper.hpp), [`io/header_parser.hpp`](../include/slabflux/io/header_parser.hpp), [`io/io_uring_durable_journal.hpp`](../include/slabflux/io/io_uring_durable_journal.hpp), [`io/mirrored_journal.hpp`](../include/slabflux/io/mirrored_journal.hpp), [`io/rio_duplex.hpp`](../include/slabflux/io/rio_duplex.hpp), [`io/rio_egress.hpp`](../include/slabflux/io/rio_egress.hpp), [`io/rio_ingress.hpp`](../include/slabflux/io/rio_ingress.hpp), [`io/shm_arena_duplex.hpp`](../include/slabflux/io/shm_arena_duplex.hpp), [`io/shm_duplex.hpp`](../include/slabflux/io/shm_duplex.hpp), [`io/shm_egress.hpp`](../include/slabflux/io/shm_egress.hpp), [`io/shm_ingress.hpp`](../include/slabflux/io/shm_ingress.hpp), [`io/shm_inline_duplex.hpp`](../include/slabflux/io/shm_inline_duplex.hpp), [`io/shm_journal_duplex.hpp`](../include/slabflux/io/shm_journal_duplex.hpp), [`io/simd_parser.hpp`](../include/slabflux/io/simd_parser.hpp), [`io/socket_duplex.hpp`](../include/slabflux/io/socket_duplex.hpp), [`io/socket_egress.hpp`](../include/slabflux/io/socket_egress.hpp), [`io/socket_ingress.hpp`](../include/slabflux/io/socket_ingress.hpp), [`io/stack.hpp`](../include/slabflux/io/stack.hpp), [`io/strategy.hpp`](../include/slabflux/io/strategy.hpp), [`io/uring_duplex.hpp`](../include/slabflux/io/uring_duplex.hpp), [`io/uring_duplex_stream.hpp`](../include/slabflux/io/uring_duplex_stream.hpp), [`io/uring_duplex_xdp.hpp`](../include/slabflux/io/uring_duplex_xdp.hpp), [`io/uring_egress.hpp`](../include/slabflux/io/uring_egress.hpp), [`io/uring_egress_stream.hpp`](../include/slabflux/io/uring_egress_stream.hpp), [`io/uring_egress_xdp.hpp`](../include/slabflux/io/uring_egress_xdp.hpp), [`io/uring_ingress.hpp`](../include/slabflux/io/uring_ingress.hpp), [`io/uring_ingress_stream.hpp`](../include/slabflux/io/uring_ingress_stream.hpp), [`io/uring_ingress_xdp.hpp`](../include/slabflux/io/uring_ingress_xdp.hpp), [`io/uring_shim.hpp`](../include/slabflux/io/uring_shim.hpp), [`io/vectorized_stream_dispatcher.hpp`](../include/slabflux/io/vectorized_stream_dispatcher.hpp), [`io/wire_latency_monitor.hpp`](../include/slabflux/io/wire_latency_monitor.hpp), [`io/xdp_shim.hpp`](../include/slabflux/io/xdp_shim.hpp) |
| `logic` | 1 | [`logic/logic.hpp`](../include/slabflux/logic/logic.hpp) |
| `math` | 1 | [`math/fixed_math.hpp`](../include/slabflux/math/fixed_math.hpp) |
| `mesh` | 2 | [`mesh/causal_ingress_router.hpp`](../include/slabflux/mesh/causal_ingress_router.hpp), [`mesh/causal_mesh.hpp`](../include/slabflux/mesh/causal_mesh.hpp) |
| `mgmt` | 1 | [`mgmt/management_nanoscope.hpp`](../include/slabflux/mgmt/management_nanoscope.hpp) |
| `net` | 51 | [`net/arp_matrix.hpp`](../include/slabflux/net/arp_matrix.hpp), [`net/autologous_isomorphism.hpp`](../include/slabflux/net/autologous_isomorphism.hpp), [`net/autotelic_chrysalis.hpp`](../include/slabflux/net/autotelic_chrysalis.hpp), [`net/backpressure_monitor.hpp`](../include/slabflux/net/backpressure_monitor.hpp), [`net/bimodal_shield_wiring.hpp`](../include/slabflux/net/bimodal_shield_wiring.hpp), [`net/bridge.hpp`](../include/slabflux/net/bridge.hpp), [`net/delta_broadcaster.hpp`](../include/slabflux/net/delta_broadcaster.hpp), [`net/delta_compressor.hpp`](../include/slabflux/net/delta_compressor.hpp), [`net/demux_gateway.hpp`](../include/slabflux/net/demux_gateway.hpp), [`net/egress_shield_wiring.hpp`](../include/slabflux/net/egress_shield_wiring.hpp), [`net/hkdf_sha256.hpp`](../include/slabflux/net/hkdf_sha256.hpp), [`net/http2_parser.hpp`](../include/slabflux/net/http2_parser.hpp), [`net/ip_spatial_defragmenter.hpp`](../include/slabflux/net/ip_spatial_defragmenter.hpp), [`net/ip_spatial_defragmenter_ipv6.hpp`](../include/slabflux/net/ip_spatial_defragmenter_ipv6.hpp), [`net/matrix_nexus.hpp`](../include/slabflux/net/matrix_nexus.hpp), [`net/mesh_router.hpp`](../include/slabflux/net/mesh_router.hpp), [`net/multicast_egress.hpp`](../include/slabflux/net/multicast_egress.hpp), [`net/nack_handler.hpp`](../include/slabflux/net/nack_handler.hpp), [`net/ndp_matrix.hpp`](../include/slabflux/net/ndp_matrix.hpp), [`net/network_conduit.hpp`](../include/slabflux/net/network_conduit.hpp), [`net/network_conduit_virtual.hpp`](../include/slabflux/net/network_conduit_virtual.hpp), [`net/network_replicator.hpp`](../include/slabflux/net/network_replicator.hpp), [`net/networked_replicator.hpp`](../include/slabflux/net/networked_replicator.hpp), [`net/nexus_connector.hpp`](../include/slabflux/net/nexus_connector.hpp), [`net/public_tcp_gateway.hpp`](../include/slabflux/net/public_tcp_gateway.hpp), [`net/quic_engine.hpp`](../include/slabflux/net/quic_engine.hpp), [`net/raw_arp_frame.hpp`](../include/slabflux/net/raw_arp_frame.hpp), [`net/raw_tcp_ipv4_frame.hpp`](../include/slabflux/net/raw_tcp_ipv4_frame.hpp), [`net/raw_tcp_ipv6_frame.hpp`](../include/slabflux/net/raw_tcp_ipv6_frame.hpp), [`net/raw_udp_ipv4_frame.hpp`](../include/slabflux/net/raw_udp_ipv4_frame.hpp), [`net/raw_udp_ipv6_frame.hpp`](../include/slabflux/net/raw_udp_ipv6_frame.hpp), [`net/retransmission_buffer.hpp`](../include/slabflux/net/retransmission_buffer.hpp), [`net/rss_orchestrator.hpp`](../include/slabflux/net/rss_orchestrator.hpp), [`net/server_ingress.hpp`](../include/slabflux/net/server_ingress.hpp), [`net/snapshot_sync.hpp`](../include/slabflux/net/snapshot_sync.hpp), [`net/state_streamer.hpp`](../include/slabflux/net/state_streamer.hpp), [`net/tcp_flow_engine.hpp`](../include/slabflux/net/tcp_flow_engine.hpp), [`net/tcp_gateway.hpp`](../include/slabflux/net/tcp_gateway.hpp), [`net/tcp_retransmit_timer.hpp`](../include/slabflux/net/tcp_retransmit_timer.hpp), [`net/tcp_spatial_ooo_matrix.hpp`](../include/slabflux/net/tcp_spatial_ooo_matrix.hpp), [`net/tcp_syn_cookie.hpp`](../include/slabflux/net/tcp_syn_cookie.hpp), [`net/tcp_temporal_wheel.hpp`](../include/slabflux/net/tcp_temporal_wheel.hpp), [`net/tcp_transmission_control_block.hpp`](../include/slabflux/net/tcp_transmission_control_block.hpp), [`net/tcp_wire_engine.hpp`](../include/slabflux/net/tcp_wire_engine.hpp), [`net/tls_13_handshake.hpp`](../include/slabflux/net/tls_13_handshake.hpp), [`net/virtual_tcp_acceptor.hpp`](../include/slabflux/net/virtual_tcp_acceptor.hpp), [`net/virtual_tcp_listener.hpp`](../include/slabflux/net/virtual_tcp_listener.hpp), [`net/virtual_tcp_socket.hpp`](../include/slabflux/net/virtual_tcp_socket.hpp), [`net/virtual_tls_socket.hpp`](../include/slabflux/net/virtual_tls_socket.hpp), [`net/virtual_udp_socket.hpp`](../include/slabflux/net/virtual_udp_socket.hpp), [`net/wire_frame_lsn.hpp`](../include/slabflux/net/wire_frame_lsn.hpp) |
| `oracle` | 1 | [`oracle/oracle.hpp`](../include/slabflux/oracle/oracle.hpp) |
| `orchestration` | 2 | [`orchestration/distributed_state_matrix.hpp`](../include/slabflux/orchestration/distributed_state_matrix.hpp), [`orchestration/failover_orchestrator.hpp`](../include/slabflux/orchestration/failover_orchestrator.hpp) |
| `pipeline` | 7 | [`pipeline/ancestor_expansion.hpp`](../include/slabflux/pipeline/ancestor_expansion.hpp), [`pipeline/context_vault.hpp`](../include/slabflux/pipeline/context_vault.hpp), [`pipeline/dispatch_unroller.hpp`](../include/slabflux/pipeline/dispatch_unroller.hpp), [`pipeline/inverse_priority.hpp`](../include/slabflux/pipeline/inverse_priority.hpp), [`pipeline/phase_engine.hpp`](../include/slabflux/pipeline/phase_engine.hpp), [`pipeline/signature_router.hpp`](../include/slabflux/pipeline/signature_router.hpp), [`pipeline/typelist_algebra.hpp`](../include/slabflux/pipeline/typelist_algebra.hpp) |
| `platform` | 4 | [`platform/external_bridge.hpp`](../include/slabflux/platform/external_bridge.hpp), [`platform/fabric.hpp`](../include/slabflux/platform/fabric.hpp), [`platform/os.hpp`](../include/slabflux/platform/os.hpp), [`platform/speculative_consensus.hpp`](../include/slabflux/platform/speculative_consensus.hpp) |
| `reactor` | 1 | [`reactor/reactor.hpp`](../include/slabflux/reactor/reactor.hpp) |
| `rte` | 11 | [`rte/branch_predictor_warmer.hpp`](../include/slabflux/rte/branch_predictor_warmer.hpp), [`rte/environment.hpp`](../include/slabflux/rte/environment.hpp), [`rte/error_arbiter.hpp`](../include/slabflux/rte/error_arbiter.hpp), [`rte/event_arbiter.hpp`](../include/slabflux/rte/event_arbiter.hpp), [`rte/exit.hpp`](../include/slabflux/rte/exit.hpp), [`rte/flow_controller.hpp`](../include/slabflux/rte/flow_controller.hpp), [`rte/fractal_node.hpp`](../include/slabflux/rte/fractal_node.hpp), [`rte/ignition_manifest.hpp`](../include/slabflux/rte/ignition_manifest.hpp), [`rte/jitter_audit.hpp`](../include/slabflux/rte/jitter_audit.hpp), [`rte/orthogonal_error_arbiter.hpp`](../include/slabflux/rte/orthogonal_error_arbiter.hpp), [`rte/pipeline_warmer.hpp`](../include/slabflux/rte/pipeline_warmer.hpp) |
| `runtime` | 1 | [`runtime/node_runtime.hpp`](../include/slabflux/runtime/node_runtime.hpp) |
| `security` | 18 | [`security/aes_gcm_hardware.hpp`](../include/slabflux/security/aes_gcm_hardware.hpp), [`security/autologous_isomorphism.hpp`](../include/slabflux/security/autologous_isomorphism.hpp), [`security/autotelic_chrysalis.hpp`](../include/slabflux/security/autotelic_chrysalis.hpp), [`security/client_spki_whitelist.hpp`](../include/slabflux/security/client_spki_whitelist.hpp), [`security/embedded_certificate.hpp`](../include/slabflux/security/embedded_certificate.hpp), [`security/hkdf_hardware.hpp`](../include/slabflux/security/hkdf_hardware.hpp), [`security/judge.hpp`](../include/slabflux/security/judge.hpp), [`security/kinetic_inscription.hpp`](../include/slabflux/security/kinetic_inscription.hpp), [`security/mdl_state_array.hpp`](../include/slabflux/security/mdl_state_array.hpp), [`security/minkowski_lattice.hpp`](../include/slabflux/security/minkowski_lattice.hpp), [`security/mtls_policy_engine.hpp`](../include/slabflux/security/mtls_policy_engine.hpp), [`security/secure_ingress.hpp`](../include/slabflux/security/secure_ingress.hpp), [`security/sha256_hardware.hpp`](../include/slabflux/security/sha256_hardware.hpp), [`security/sovereign_signal.hpp`](../include/slabflux/security/sovereign_signal.hpp), [`security/tls_handshake_machine.hpp`](../include/slabflux/security/tls_handshake_machine.hpp), [`security/tls_record_extractor.hpp`](../include/slabflux/security/tls_record_extractor.hpp), [`security/tls_record_layer.hpp`](../include/slabflux/security/tls_record_layer.hpp), [`security/x509_validator.hpp`](../include/slabflux/security/x509_validator.hpp) |
| `storage` | 4 | [`storage/durable_sink.hpp`](../include/slabflux/storage/durable_sink.hpp), [`storage/durable_source.hpp`](../include/slabflux/storage/durable_source.hpp), [`storage/durable_storage.hpp`](../include/slabflux/storage/durable_storage.hpp), [`storage/journal_tail_validator.hpp`](../include/slabflux/storage/journal_tail_validator.hpp) |
| `supplemental` | 8 | [`supplemental/async_logger.hpp`](../include/slabflux/supplemental/async_logger.hpp), [`supplemental/blaster_node.hpp`](../include/slabflux/supplemental/blaster_node.hpp), [`supplemental/chaos_engine.hpp`](../include/slabflux/supplemental/chaos_engine.hpp), [`supplemental/environment.hpp`](../include/slabflux/supplemental/environment.hpp), [`supplemental/load_generator.hpp`](../include/slabflux/supplemental/load_generator.hpp), [`supplemental/session_matrix.hpp`](../include/slabflux/supplemental/session_matrix.hpp), [`supplemental/telemetry.hpp`](../include/slabflux/supplemental/telemetry.hpp), [`supplemental/telemetry_gateway.hpp`](../include/slabflux/supplemental/telemetry_gateway.hpp) |
| `sys` | 55 | [`sys/admin_interface.hpp`](../include/slabflux/sys/admin_interface.hpp), [`sys/alignment_checks.hpp`](../include/slabflux/sys/alignment_checks.hpp), [`sys/audit_ledger.hpp`](../include/slabflux/sys/audit_ledger.hpp), [`sys/binary_seal.hpp`](../include/slabflux/sys/binary_seal.hpp), [`sys/blackbox_recorder.hpp`](../include/slabflux/sys/blackbox_recorder.hpp), [`sys/board_monitor.hpp`](../include/slabflux/sys/board_monitor.hpp), [`sys/cache_partitioner.hpp`](../include/slabflux/sys/cache_partitioner.hpp), [`sys/clock_node.hpp`](../include/slabflux/sys/clock_node.hpp), [`sys/clock_steerer.hpp`](../include/slabflux/sys/clock_steerer.hpp), [`sys/config_bridge.hpp`](../include/slabflux/sys/config_bridge.hpp), [`sys/ecc_monitor.hpp`](../include/slabflux/sys/ecc_monitor.hpp), [`sys/entropy.hpp`](../include/slabflux/sys/entropy.hpp), [`sys/entropy_anchor.hpp`](../include/slabflux/sys/entropy_anchor.hpp), [`sys/fpu_shield.hpp`](../include/slabflux/sys/fpu_shield.hpp), [`sys/gpu_accelerator.hpp`](../include/slabflux/sys/gpu_accelerator.hpp), [`sys/hardware_telemetry.hpp`](../include/slabflux/sys/hardware_telemetry.hpp), [`sys/heartbeat_monitor.hpp`](../include/slabflux/sys/heartbeat_monitor.hpp), [`sys/hlc_clock.hpp`](../include/slabflux/sys/hlc_clock.hpp), [`sys/hugepage_allocator.hpp`](../include/slabflux/sys/hugepage_allocator.hpp), [`sys/immutable_config.hpp`](../include/slabflux/sys/immutable_config.hpp), [`sys/isa_guard.hpp`](../include/slabflux/sys/isa_guard.hpp), [`sys/layout_guard.hpp`](../include/slabflux/sys/layout_guard.hpp), [`sys/lbr_analyzer.hpp`](../include/slabflux/sys/lbr_analyzer.hpp), [`sys/liveness_watchdog.hpp`](../include/slabflux/sys/liveness_watchdog.hpp), [`sys/lsn_heartbeat.hpp`](../include/slabflux/sys/lsn_heartbeat.hpp), [`sys/mce_listener.hpp`](../include/slabflux/sys/mce_listener.hpp), [`sys/mesh_map.hpp`](../include/slabflux/sys/mesh_map.hpp), [`sys/msr_silencer.hpp`](../include/slabflux/sys/msr_silencer.hpp), [`sys/offset_ptr.hpp`](../include/slabflux/sys/offset_ptr.hpp), [`sys/pcie_aer_guard.hpp`](../include/slabflux/sys/pcie_aer_guard.hpp), [`sys/power_governor.hpp`](../include/slabflux/sys/power_governor.hpp), [`sys/pps_latch.hpp`](../include/slabflux/sys/pps_latch.hpp), [`sys/ptp_clock_mapper.hpp`](../include/slabflux/sys/ptp_clock_mapper.hpp), [`sys/schema.hpp`](../include/slabflux/sys/schema.hpp), [`sys/signal_shield.hpp`](../include/slabflux/sys/signal_shield.hpp), [`sys/slab_scrubber.hpp`](../include/slabflux/sys/slab_scrubber.hpp), [`sys/smi_monitor.hpp`](../include/slabflux/sys/smi_monitor.hpp), [`sys/sovereign_thread.hpp`](../include/slabflux/sys/sovereign_thread.hpp), [`sys/spacetime_envelope.hpp`](../include/slabflux/sys/spacetime_envelope.hpp), [`sys/stack_guard.hpp`](../include/slabflux/sys/stack_guard.hpp), [`sys/state_migrator.hpp`](../include/slabflux/sys/state_migrator.hpp), [`sys/static_topology.hpp`](../include/slabflux/sys/static_topology.hpp), [`sys/sys_events.hpp`](../include/slabflux/sys/sys_events.hpp), [`sys/telemetry_node.hpp`](../include/slabflux/sys/telemetry_node.hpp), [`sys/thermal_guard.hpp`](../include/slabflux/sys/thermal_guard.hpp), [`sys/thermal_soak.hpp`](../include/slabflux/sys/thermal_soak.hpp), [`sys/tick_event.hpp`](../include/slabflux/sys/tick_event.hpp), [`sys/tier_guard.hpp`](../include/slabflux/sys/tier_guard.hpp), [`sys/time.hpp`](../include/slabflux/sys/time.hpp), [`sys/tls_accelerator.hpp`](../include/slabflux/sys/tls_accelerator.hpp), [`sys/topology_enforcer.hpp`](../include/slabflux/sys/topology_enforcer.hpp), [`sys/topology_scanner.hpp`](../include/slabflux/sys/topology_scanner.hpp), [`sys/tpm_attestor.hpp`](../include/slabflux/sys/tpm_attestor.hpp), [`sys/uncore_lock.hpp`](../include/slabflux/sys/uncore_lock.hpp), [`sys/watchdog_shield.hpp`](../include/slabflux/sys/watchdog_shield.hpp) |
| `test` | 1 | [`test/chaos_injector.hpp`](../include/slabflux/test/chaos_injector.hpp) |
| `transport` | 19 | [`transport/baremetal_json_parser.hpp`](../include/slabflux/transport/baremetal_json_parser.hpp), [`transport/baremetal_parser.hpp`](../include/slabflux/transport/baremetal_parser.hpp), [`transport/egress_envelope.hpp`](../include/slabflux/transport/egress_envelope.hpp), [`transport/hpack.hpp`](../include/slabflux/transport/hpack.hpp), [`transport/hpack_huffman.hpp`](../include/slabflux/transport/hpack_huffman.hpp), [`transport/http.hpp`](../include/slabflux/transport/http.hpp), [`transport/http2_frame_parser.hpp`](../include/slabflux/transport/http2_frame_parser.hpp), [`transport/http2_parser.hpp`](../include/slabflux/transport/http2_parser.hpp), [`transport/http_avx.hpp`](../include/slabflux/transport/http_avx.hpp), [`transport/http_frame.hpp`](../include/slabflux/transport/http_frame.hpp), [`transport/http_producer.hpp`](../include/slabflux/transport/http_producer.hpp), [`transport/http_suite.hpp`](../include/slabflux/transport/http_suite.hpp), [`transport/json_producer.hpp`](../include/slabflux/transport/json_producer.hpp), [`transport/json_simd_utils.hpp`](../include/slabflux/transport/json_simd_utils.hpp), [`transport/session_context.hpp`](../include/slabflux/transport/session_context.hpp), [`transport/tcp_stream_defragmenter.hpp`](../include/slabflux/transport/tcp_stream_defragmenter.hpp), [`transport/tcp_stream_fragmenter.hpp`](../include/slabflux/transport/tcp_stream_fragmenter.hpp), [`transport/tcp_stream_session.hpp`](../include/slabflux/transport/tcp_stream_session.hpp), [`transport/wire_protocol.hpp`](../include/slabflux/transport/wire_protocol.hpp) |
| `workflow` | 2 | [`workflow/saga.hpp`](../include/slabflux/workflow/saga.hpp), [`workflow/state_machine.hpp`](../include/slabflux/workflow/state_machine.hpp) |

> **Note on optional/legacy headers:** [`security/secure_ingress.hpp`](../include/slabflux/security/secure_ingress.hpp) requires optional `libsodium-dev`. Five legacy prototype headers ([`core/chip_genesis.hpp`](../include/slabflux/core/chip_genesis.hpp), [`debug/replay_validator.hpp`](../include/slabflux/debug/replay_validator.hpp), [`hft/cognitive_synapse.hpp`](../include/slabflux/hft/cognitive_synapse.hpp), [`net/snapshot_sync.hpp`](../include/slabflux/net/snapshot_sync.hpp), [`reactor/reactor.hpp`](../include/slabflux/reactor/reactor.hpp)) are marked `@deprecated` and guarded behind `SLABFLUX_ENABLE_LEGACY` so all `398/399` headers compile cleanly standalone.
