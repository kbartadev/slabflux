# SLABFLUX System ABI Technology Map: Index

**Why it exists:** Deterministic, nanosecond-scale execution cannot tolerate OS scheduling jitter, lazy FPU context switches, page faults, thermal throttling, silent hardware errors (ECC/MCE/PCIe AER), or cache-line false sharing. The `sys` subsystem exposes direct hardware, kernel-ABI, and compile-time layout primitives to lock down the silicon environment and monitor hardware health without hot-path syscalls.

**How it fits into SlabFlux:** At thread ignition, `sovereign_thread` composes `signal_shield`, `stack_guard`, `fpu_shield`, `topology_enforcer`, and `isa_guard` to isolate execution cores, while `hugepage_allocator`, `tier_guard`, `cache_partitioner`, and `mesh_map` pin memory and L3 cache ways to local NUMA nodes. During runtime, `admin_interface` and `config_bridge` bridge control-plane directives, `audit_ledger`, `blackbox_recorder`, and `spacetime_envelope` record faults and integrity seals, and hardware monitors (`thermal_guard`, `ecc_monitor`, `mce_listener`, `smi_monitor`, `pcie_aer_guard`, `watchdog_shield`) guard physical reliability.

## 1. Baremetal Wrappers
- [Blueprint: System ABI](./blueprint_sys.md) — Architectural role and API quick-reference for `admin_interface`, `alignment_checks`, `audit_ledger`, and `binary_seal`.
- [Foundation: System ABI](./foundation_sys.md) — Hardware and ABI rationale for POD control commands, 64-byte false-sharing assertions, PMEM audit ledgers, and AVX2 binary signature scans.

## 2. Components & Additional References
- [Admin Interface Docs](./admin_interface.md) — POD `admin_command` envelope and `admin_cmd_type` opcodes for deterministic control-plane directives.
- [Audit Ledger Docs](./audit_ledger.md) | [Foundation](./audit_ledger_foundation.md) — Append-only `mmap`/PMEM diagnostic ledger with `_mm_clwb` flushes and AVX-512 gather LSN lookups.
- [Binary Seal Docs](./binary_seal.md) — Compile-time build metadata (`SLAB_BUILD_ID`) and AVX2-accelerated `"GNU\0"` ELF signature verification.
- [Blackbox Recorder Docs](./blackbox_recorder.md) — Syscall-free circular flight-data memory buffer preserving pre-crash micro-architectural state.
- [Cache Partitioner Docs](./cache_partitioner.md) — L3 cache isolation primitives preventing background tasks from evicting hot-path working sets.
- [FPU Shield Docs](./fpu_shield.md) | [Foundation](./fpu_shield_foundation.md) — Eager FPU state initialization and denormal/subnormal microcode-assist prevention.
- [GPU Accelerator Docs](./gpu_accelerator.md) — Unified boundary for offloading large tensor workloads from the CPU mesh to asynchronous CUDA hardware.
- [Hardware Telemetry Docs](./hardware_telemetry.md) — Direct CPU Performance Monitoring Unit (PMU) and Last Branch Record (`lbr_analyzer`) profiling without `perf` observer distortion.
- [Hardware Topology Docs](./hardware_topology.md) — Physical silicon topology interrogation and enforcement across CPU cores, memory controllers, and PCIe lanes.
- [Integrity Seal Docs](./integrity_seal.md) — Lightweight runtime integrity verification detecting silent data corruption or cross-node state divergence.
- [ISA Guard Docs](./isa_guard.md) — Pre-initialization x86-64 CPU instruction set feature detection and validation.
- [Liveness Watchdog Docs](./liveness_watchdog.md) — Cycle-exact execution budget enforcement (`liveness_watchdog`, `temporal_guard`) to catch handler stalls or deadlocks.
- [MCE Listener Docs](./mce_listener.md) — Non-blocking `/dev/mcelog` monitor detecting uncorrected Machine Check Exceptions off the hot path.
- [MSR Silencer Docs](./msr_silencer.md) — Hardware prefetcher control via Model-Specific Registers to eliminate speculative cache-line pollution on ring buffers.
- [PCIe AER Guard Docs](./pcie_aer_guard.md) — PCIe Advanced Error Reporting (AER) register monitor reading device Extended Configuration Space.
- [Power Governor Docs](./power_governor.md) — CPU frequency and C-state/uncore locking preventing deep-sleep wake-up latency spikes.
- [SMI Monitor Docs](./smi_monitor.md) — System Management Interrupt (SMI) detector identifying firmware-induced CPU freezes.
- [Spacetime Envelope Docs](./spacetime_envelope.md) — SIMD-computed Minkowski Data Lattice (`spacetime_envelope<T>`) providing zero-copy, branchless payload integrity.
- [TPM Attestor Docs](./tpm_attestor.md) — Hardware TPM identity attestation and measured-environment verification for regulatory compliance.

## Source-Aligned Header Docs
- [Board Monitor Docs](./board_monitor.md) — Cluster-wide LSN lag auditor tracking up to 256 nodes against a master horizon.
- [Config Bridge Docs](./config_bridge.md) — Lock-free double-buffered live reconfiguration channel between `PLATFORM` writer and `COMPUTE` reader threads.
- [ECC Monitor Docs](./ecc_monitor.md) — Direct `/dev/cpu/0/msr` x86 Machine Check Architecture (MCA) reader for hardware memory error detection.
- [Entropy Anchor Docs](./entropy_anchor.md) — Ignition-time 64-bit seed capture using hardware TRNG instructions with `std::random_device` fallback.
- [Heartbeat Monitor Docs](./heartbeat_monitor.md) — Atomic sequence counter and `__rdtsc()` liveness heartbeat updated by the `COMPUTE` loop.
- [Layout Guard Docs](./layout_guard.md) — Compile-time 64-bit ABI fingerprint derived from reflected type name, size, and alignment.
- [Mesh Map Docs](./mesh_map.md) — `libnuma` SLIT distance matrix calibrator mapping NUMA node locality at construction time.
- [PPS Latch Docs](./pps_latch.md) — Linux `/dev/ptp0` (`PTP_SYS_OFFSET_EXTENDED`) hardware clock latching and system-to-PHC offset sampler.
- [Signal Shield Docs](./signal_shield.md) — Per-thread POSIX signal masking isolating deterministic compute threads from asynchronous OS interrupts.
- [Slab Scrubber Docs](./slab_scrubber.md) — Periodic background memory pool scrubber detecting Silent Data Corruption (SDC).
- [Sovereign Thread Docs](./sovereign_thread.md) — Thread bootstrapper applying SlabFlux hardware protections at ignition to shed OS-scheduled jitter.
- [Stack Guard Docs](./stack_guard.md) — Startup stack page pre-faulting and `::mlockall(MCL_CURRENT | MCL_FUTURE)` memory locking.
- [State Migrator Docs](./state_migrator.md) — Schema-driven binary state copier enabling zero-serialization live upgrades across versions.
- [Static Topology Docs](./static_topology.md) — Compile-time `constexpr` cluster map encoding peer IDs, IPv4 addresses, ports, and locality.
- [Sys Events Docs](./sys_events.md) — Compact, 16-byte-aligned `link_dead_event` and `link_ready_event` POD payloads for topology state changes.
- [Thermal Guard Docs](./thermal_guard.md) — Direct `IA32_THERM_STATUS` (`0x19C`) MSR monitor guarding against CPU thermal throttling.
- [Tier Guard Docs](./tier_guard.md) — NUMA page-policy enforcer keeping Slab allocations in Near-Memory DRAM rather than Far-Memory (CXL/PMEM).
- [TLS Accelerator Docs](./tls_accelerator.md) — Kernel TLS (`kTLS`) `AES-GCM-256` transmit (`TLS_TX`) offload for zero-copy encrypted TCP.
- [Watchdog Shield Docs](./watchdog_shield.md) — Asynchronous, wait-free hardware watchdog eliminating `ioctl()` syscalls from the hot path.

## Additional Components
- [Alignment Checks Docs](./alignment_checks.md) — `SLAB_ENFORCE_ISOLATION` macro asserting $\ge$ 64-byte `offsetof` separation between concurrent struct members.
- [Clock Steerer Docs](./clock_steerer.md) — FPU-free Q32.32 fixed-point TSC drift compensator scaling raw cycle deltas to synchronized nanoseconds.
- [Entropy Docs](./entropy.md) — Zero-syscall 64-bit hardware entropy generator (`get_quantum_seed`) using `RDRAND` and CPU topology.
- [Hugepage Allocator Docs](./hugepage_allocator.md) — `mmap(2)` 2 MiB hugepage region allocator with optional `mbind()` NUMA node pinning.
- [Immutable Config Docs](./immutable_config.md) — Fixed-size POD `slabflux::sys::config` block hashed and recorded in the Journal at LSN 0.
- [LSN Heartbeat Docs](./lsn_heartbeat.md) — Cache-line-aligned, lock-free `lsn_heartbeat` progress publisher updated after each state transition.
- [Offset Ptr Docs](./offset_ptr.md) — Self-relative smart pointer storing signed byte displacements for relocatable shared-memory regions.
- [PTP Clock Mapper Docs](./ptp_clock_mapper.md) — Single-writer, multi-reader seqlock translating CPU TSC cycles to absolute PTP nanoseconds.
- [Telemetry Node Docs](./telemetry_node.md) — Lock-free per-core `core_metrics` counters paired with an out-of-band reporting node.
- [Thermal Soak Docs](./thermal_soak.md) — Stateless TSC-paced CPU thermal pre-conditioning loop avoiding `std::chrono` and OS sleep calls.
- [Tick Event Docs](./tick_event.md) — 16-byte-aligned hardware-synchronized time pulse record persisted in the Journal for deterministic time replay.
- [Time Docs](./time.md) — Lightweight `slabflux::sys::time` wrapper aligning CPU TSC to a White Rabbit PTP TAI timeline via a calibrated offset.
- [Topology Enforcer Docs](./topology_enforcer.md) — Stateless runtime verifier that detects and aborts on thread-to-core affinity violations.
- [Topology Scanner Docs](./topology_scanner.md) — Hardware L3 cache proximity discoverer using CPUID Leaf `0x01` instead of container `sysfs` masks.
