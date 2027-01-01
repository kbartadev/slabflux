# SLABFLUX: Code Examples

The examples are categorized by complexity and architectural layer, providing a hands-on guide to mastering deterministic, allocation-free event-driven systems.

### 📂 01_core_patterns
Fundamental building blocks and structural idioms.
* **[Cascading Pipelines](./01_core_patterns/01_cascading_pipeline.cpp)**: Composition-based event processing without OOP fragmentation.
* **[C++20 Concepts](./01_core_patterns/02_cxx20_concepts.cpp)**: Structural recognition of events without common base classes.

### 📂 02_concurrency_and_routing
Mastering the flux between hardware cores.
* **[SPSC Bus](./02_concurrency_and_routing/01_lockfree_spsc_bus.cpp)**: Contention-free, lock-free communication between threads.
* **[Fan-In Polling](./02_concurrency_and_routing/02_fan_in_polling.cpp)**: Fair event extraction from multiple sources using the `round_robin_poller`.
* **[Sharding](./02_concurrency_and_routing/03_sharding.cpp)**: Deterministic load balancing using the `round_robin_switch`.

### 📂 03_resilience_and_control
Operational safety and system integrity under maximum load.
* **[Backpressure Drops](./03_resilience_and_control/01_backpressure_drops.cpp)**: Managing buffer overflows deterministically without blocking.
* **[Heartbeat Timeouts](./03_resilience_and_control/02_heartbeat_timeouts.cpp)**: Sub-millisecond connection state and lifecycle tracking.
* **[Graceful Drain](./03_resilience_and_control/03_graceful_drain.cpp)**: Safe, leak-free pipeline teardowns enforcing raw pointer lifecycle rules.
* **[Cache Line Isolation](./03_resilience_and_control/04_cache_line_isolation.cpp)**: Preventing false-sharing across CPU and NUMA nodes.

### 📂 04_showcase
Production-ready architectural topologies demonstrating the engine's general-purpose flexibility.
* **[Deterministic Network Routing](./04_showcase/01_deterministic_network_routing.cpp)**: A high-performance Layer-7 packet gateway.
* **[Zero Allocation Hotpath](./04_showcase/02_zero_allocation_hotpath.cpp)**: End-to-end flow with absolutely zero OS-level heap usage.
* **[Compile-Time Tag Demuxing](./04_showcase/03_compile_time_tag_demuxing.cpp)**: Ultra-low latency risk validation engine featuring automated type-to-ID compile-time extraction, explicit cache-line isolation, and branchless jump-table (fold expression) routing.
* **[Autonomous Drone ECS](./04_showcase/04_autonomous_drone_ecs.cpp)**: Using the framework for high-tickrate telemetry and spatial control.
* **[Ultimate Logic Synthesis](./04_showcase/05_ultimate_logic_synthetis.cpp)**: Enterprise pipeline incorporating Native Multiple Inheritance and Matrix Routing.
* **[Bimodal Integration](./04_showcase/06_bimodal_hft_integration.cpp)**: Managing high-frequency data ingestion alongside slower stateful logic seamlessly.

### 📂 05_system_stress_audits
Demonstrating deterministic core capabilities and line-rate thresholds under high-pressure synthetic scenarios.
* **[HFT Ingress Parsing Showcase](./05_system_stress_audits/01_hft_benchmark.cpp)**: Validates end-to-end zero-copy event ingestion, static compile-time pipeline dispatch, and sub-microsecond signal generation latency.
* **[Conduit Saturation Showcase](./05_system_stress_audits/02_bridge_sync_benchmark.cpp)**: A side-by-side throughput audit demonstrating lock-free SPSC thread-boundary crossings and cache-line isolation under maximum saturation.

### 📂 06_classes
Focused standalone component examples.
* **[Error Arbiter](./06_classes/error_arbiter.cpp)**: Lock-free fault quarantine and severity tracking.

### 📂 07_hft_and_simd
Zero-allocation HFT venue primitives, SIMD HTTP/1.1 parsing, and hardware cryptography.
* **[End-to-End HFT Venue Pipeline](./07_hft_and_simd/01_hft_itch_lob_ouch_pipeline.cpp)**: `MoldUDP64 → ITCH 5.0 → limit_order_book → pre_trade_risk → OUCH 4.2 → drop_copy_ledger`.
* **[FIX 4.4 Order Codec](./07_hft_and_simd/02_fix_order_codec.cpp)**: Zero-allocation `NewOrderSingle` encode/decode with tag-10 checksum tamper rejection.
* **[Bare-Metal SIMD HTTP/1.1 Parser](./07_hft_and_simd/03_baremetal_http_parser.cpp)**: Fused AVX-512/AVX2 zero-copy HTTP/1.1 request parsing.
* **[Hardware AES-128-GCM & SHA-256](./07_hft_and_simd/04_hardware_aes_gcm_sha256.cpp)**: SHA-NI SHA-256 NIST `"abc"` KAT and VAES/VPCLMULQDQ AES-128-GCM round-trip.
* **[Bare-Metal HTTP/1.1 Server](./07_hft_and_simd/05_baremetal_http_server.cpp)**: Keep-alive HTTP/1.1 server using `baremetal_parser`, prebaked response templates, and built-in `--selftest`.

### 📂 08_gaming_ai_and_dist
Non-HFT domains: lockstep game physics, deterministic AI, distributed causal ordering, workflows, and telemetry.
* **[Deterministic AI & Fixed-Point Math](./08_gaming_ai_and_dist/01_deterministic_ai_and_math.cpp)**: Q16.16 math, fast AI activations (`sigmoid`, fixed-point `ReLU`), and LSN-seeded reproducible RNG.
* **[Distributed Causal Sequencer & Saga](./08_gaming_ai_and_dist/02_distributed_causal_saga.cpp)**: Out-of-order packet reassembly (`dist::causal_sequencer`) and `workflow::deterministic_saga`.
* **[Lockstep Game Tick & Stack Guard](./08_gaming_ai_and_dist/03_game_tick_telemetry_and_stack_guard.cpp)**: 60 Hz fixed-point physics, `sys::stack_guard` pre-faulting, and `supplemental::telemetry_wrapper`.

### 📂 09_automation_io_and_cluster
Industrial automation/robotics, cluster causal replication, and durable WAL layout.
* **[Industrial Automation Tensor Signal](./09_automation_io_and_cluster/01_industrial_automation_tensor_signal.cpp)**: `automation::PhysicalSignal` concept and 32-byte AVX alignment check.
* **[Cluster Causal Mesh & WAL Layout](./09_automation_io_and_cluster/02_cluster_causal_mesh_and_wal.cpp)**: `cluster::causal_mesh_router` HLC replication over lock-free peer conduit with `io::durable_journal` layout.
