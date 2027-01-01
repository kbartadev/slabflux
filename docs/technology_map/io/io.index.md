# SLABFLUX I/O Technology Map: Index

## Overview
Standard OS socket syscalls, kernel `sk_buff` allocations, and buffered storage I/O introduce context-switch overhead, page-cache pollution, and unpredictable tail latency. To avoid these bottlenecks across network, IPC, and NVMe persistence boundaries, the `slabflux::io` subsystem forms the ingress, egress, IPC, and durability edges of the engine. It couples NIC and storage hardware descriptor rings (`AF_XDP`, `io_uring`, `DPDK`, Windows `RIO`, POSIX `SHM`, and legacy sockets) directly to pre-allocated `core` memory pools and conduits, while providing SIMD protocol parsers, RDTSC-based time and pacing primitives, and `O_DIRECT` durable journals.

## 1. Overview & Documentation Model
- [Documentation Architecture README](./README.md) — Defines the 3-Tier Documentation Model (Header Doc, Blueprint, Foundation) used in this directory.
- [Architectural Blueprint](./blueprint_io.md) | [Foundation](./foundation_io.md) | [Foundational References](./io.md) — High-level `slabflux::io` architecture, zero-copy ring rationale, and subsystem reference index.

## 2. Reception (Ingress)
- [AF_XDP Ingress Docs](./af_xdp_ingress.md) | [Blueprint](./blueprint_af_xdp_ingress.md) | [Foundation](./foundation_af_xdp_ingress.md) — Kernel-bypass Linux `AF_XDP` packet reception mapping a `SovereignUmemProvider` pool directly as XDP UMEM.
- [io_uring Ingress Docs](./io_uring_ingress.md) | [Blueprint](./blueprint_io_uring_ingress.md) | [Foundation](./foundation_io_uring_ingress.md) — Shared-memory `io_uring` ingress architecture decoupling user-space event processing from per-packet syscalls.
- [Uring Ingress Docs](./uring_ingress.md) | [Blueprint](./blueprint_uring_ingress.md) | [Foundation](./foundation_uring_ingress.md) — `uring_ingress` `SQPOLL` + `COOP_TASKRUN` engine using `prep_recv_multishot` and a provided buffer ring to push `core::tagged_pointer` tokens.
- [io_uring Ingress Stream Docs](./uring_ingress_stream.md) | [Blueprint](./blueprint_uring_ingress_stream.md) | [Foundation](./foundation_uring_ingress_stream.md) — Stream-oriented `io_uring` ingress binding a `PoolType` to a 4096-entry provided buffer ring for synchronous `app_pipeline` dispatch.
- [io_uring Ingress XDP Docs](./uring_ingress_xdp.md) | [Blueprint](./blueprint_uring_ingress_xdp.md) | [Foundation](./foundation_uring_ingress_xdp.md) — `AF_XDP` zero-copy ingress pipeline (`uring_ingress_xdp`) using `xdp_shim` for UMEM ring management without `io_uring` data-path syscalls.
- [DPDK Ingress Docs](./dpdk_ingress.md) | [Blueprint](./blueprint_dpdk_ingress.md) | [Foundation](./foundation_dpdk_ingress.md) — Zero-syscall DPDK Poll Mode Driver (PMD) ingress polling `rte_mbuf` bursts from NIC RX queues with L1-D prefetching.
- [Socket Ingress Docs](./socket_ingress.md) | [Blueprint](./blueprint_socket_ingress.md) | [Foundation](./foundation_socket_ingress.md) — Legacy POSIX non-blocking socket ingress adapter for management traffic and socket bridging.
- [SHM Ingress Docs](./shm_ingress.md) | [Blueprint](./blueprint_shm_ingress.md) | [Foundation](./foundation_shm_ingress.md) — Zero-syscall shared-memory IPC reception polling a cross-process `spsc_ring_conduit` mapped via `shm_bridge`.

## 3. Transmission (Egress)
- [Egress Base Docs](./egress.md) | [Blueprint](./blueprint_egress.md) | [Foundation](./foundation_egress.md) — Lock-free SPSC `egress_ring` for zero-copy handoff between a Compute Core producer and Network Core consumer.
- [Baremetal Egress Docs](./baremetal_egress.md) | [Blueprint](./blueprint_baremetal_egress.md) | [Foundation](./foundation_baremetal_egress.md) — Asynchronous `io_uring` `SQPOLL` socket/FD egress engine submitting writes from pinned event buffers.
- [io_uring Egress Docs](./uring_egress.md) | [Blueprint](./blueprint_uring_egress.md) | [Foundation](./foundation_uring_egress.md) — Vectorized zero-copy `io_uring` egress draining `TargetConduit` frame tokens with optional integrity envelope validation.
- [io_uring Egress Stream Docs](./uring_egress_stream.md) | [Blueprint](./blueprint_uring_egress_stream.md) | [Foundation](./foundation_uring_egress_stream.md) — Stream-oriented `io_uring` `SQPOLL` egress engine queuing `io_uring_prep_send` (`MSG_DONTWAIT`) and reclaiming pool buffers in batches.
- [io_uring Egress XDP Docs](./uring_egress_xdp.md) | [Blueprint](./blueprint_uring_egress_xdp.md) | [Foundation](./foundation_uring_egress_xdp.md) — Zero-copy `AF_XDP` egress engine (`uring_egress_xdp` via `xdp_shim`) bridging an SPSC conduit to NIC TX/completion rings.
- [DPDK Egress Docs](./dpdk_egress.md) | [Blueprint](./blueprint_dpdk_egress.md) | [Foundation](./foundation_dpdk_egress.md) — Zero-copy DPDK TX engine attaching Slab buffers to `rte_mbuf` via `rte_pktmbuf_attach_extbuf` for `rte_eth_tx_burst`.
- [Socket Egress Docs](./socket_egress.md) | [Blueprint](./blueprint_socket_egress.md) | [Foundation](./foundation_socket_egress.md) — Legacy POSIX socket egress adapter amortizing syscalls with vectorized `sendmmsg` bursts.
- [SHM Egress Docs](./shm_egress.md) | [Blueprint](./blueprint_shm_egress.md) | [Foundation](./foundation_shm_egress.md) — Unidirectional shared-memory IPC egress draining outbound pointers in bursts of up to 32 into a cross-process ring.

## 4. Bidirectional (Duplex) & Streams
- [io_uring Duplex Docs](./uring_duplex.md) | [Blueprint](./blueprint_uring_duplex.md) | [Foundation](./foundation_uring_duplex.md) — Multiplexed full-duplex `io_uring` engine combining multishot `recv` (`BGID_INGRESS`) with batched non-blocking `send`.
- [io_uring Duplex Stream Docs](./uring_duplex_stream.md) | [Blueprint](./blueprint_uring_duplex_stream.md) — Connection-oriented TCP stream `io_uring` duplex engine backed by a single `PoolType` and Provided Buffer Ring (`BGID = 1`).
  - [Foundation](./foundation_uring_duplex_stream.md) — Architectural rationale for single-pool `uring_duplex_stream` lifecycle and buffer recycling.
- [io_uring Duplex XDP Docs](./uring_duplex_xdp.md) | [Blueprint](./blueprint_uring_duplex_xdp.md) | [Foundation](./foundation_uring_duplex_xdp.md) — Unified `AF_XDP` zero-copy duplex engine orchestrating all four XSK rings (Fill, Completion, RX, TX) via `xdp_shim`.
- [io_uring Stream Docs](./uring_stream.md) | [Blueprint](./blueprint_uring_stream.md) | [Foundation](./foundation_uring_stream.md) — Umbrella reference for stream-oriented `io_uring` ingress, egress, and duplex transports.
- [io_uring Shim Docs](./uring_shim.md) | [Blueprint](./blueprint_uring_shim.md) | [Foundation](./foundation_uring_shim.md) — Thin, zero-allocation `inline` C++ wrapper around `<liburing.h>` isolating I/O streams from raw C API calls.
- [Windows RIO Duplex Docs](./rio_duplex.md) | [Blueprint](./blueprint_rio_duplex.md) | [Foundation](./foundation_rio_duplex.md) — Windows-only (`_WIN32`/`_WIN64`) Winsock Registered I/O (RIO) bidirectional engine with pre-registered RX/TX pools.
- [Socket Duplex Docs](./socket_duplex.md) | [Blueprint](./blueprint_socket_duplex.md) | [Foundation](./foundation_socket_duplex.md) — Legacy POSIX non-blocking bidirectional socket adapter batching `recvmmsg` and `sendmmsg` over a single `fd_`.
- [SHM Duplex Docs](./shm_duplex.md) | [Blueprint](./blueprint_shm_duplex.md) | [Foundation](./foundation_shm_duplex.md) — Bidirectional POSIX shared-memory IPC transport pairing separate control and dual-SPSC data memory regions.

## 5. Parsers & Protocol Extractors
- [SIMD Parser Docs](./simd_parser.md) | [Blueprint](./blueprint_simd_parser.md) | [Foundation](./foundation_simd_parser.md) — Branchless width-selected SIMD/GPR delimiter scanning (`structural_synthesis<Width>`), header hashing, and parsing primitives.
- [Header Parser Docs](./header_parser.md) | [Blueprint](./blueprint_header_parser.md) | [Foundation](./foundation_header_parser.md) — Zero-allocation SIMD text header parser (`parse_fast`) and direct-offset Ethernet/IPv4/UDP metadata extractor.
- [Structural Parser Docs](./structural_parser.md) | [Blueprint](./blueprint_structural_parser.md) | [Foundation](./foundation_structural_parser.md) — Non-destructive protocol and header structural parsing reference in `header_parser.hpp`.
- [HTTP AVX Parser Docs](./http_avx.md) | [Blueprint](./blueprint_http_avx.md) | [Foundation](./foundation_http_avx.md) — SIMD-accelerated HTTP/1.1 request parser (`http_avx_parser`) slicing `std::string_view` fields into `http_request_event`.

## 6. Inter-Process Communication (SHM Nexus)
- [SHM Nexus Docs](./shm.md) | [Blueprint](./blueprint_shm.md) | [Foundation](./foundation_shm.md) — Overview of the zero-copy, zero-syscall Shared Memory Nexus IPC substrate for co-located SlabFlux processes.
- [SHM Bridge Docs](./shm_bridge.md) | [Blueprint](./blueprint_shm_bridge.md) | [Foundation](./foundation_shm_bridge.md) — Cross-process shared-memory interconnect mapping `spsc_ring_conduit` into POSIX/Windows shared memory.
- [Sovereign Signal Docs](./sovereign_signal.md) | [Blueprint](./blueprint_sovereign_signal.md) | [Foundation](./foundation_sovereign_signal.md) — 64-byte cache-aligned integrity envelope (`sovereign_signal<T>`) implementing Symplectic Resonance Fencing (SRF).

## 7. Persistence & Hardware Core
- [io_uring Durable Journal Docs](./io_uring_durable_journal.md) | [Blueprint](./blueprint_io_uring_durable_journal.md) | [Foundation](./foundation_io_uring_durable_journal.md) — Asynchronous `O_DIRECT` + `io_uring` `SQPOLL` write-ahead journal backed by a page-locked/HugePage memory arena.
- [Mirrored Journal Docs](./mirrored_journal.md) | [Blueprint](./blueprint_mirrored_journal.md) | [Foundation](./foundation_mirrored_journal.md) — User-space RAID-1 style synchronous replication multiplexing `O_DIRECT | O_DSYNC` writes across two isolated `io_uring` rings.
- [DPDK Core Docs](./dpdk.md) | [Blueprint](./blueprint_dpdk.md) | [Foundation](./foundation_dpdk.md) — Poll-mode Ethernet reception and transmission primitives built on DPDK (`rte_ethdev.h`, `rte_mbuf.h`).
- [Hardware Aux Docs](./hardware_aux.md) | [Blueprint](./blueprint_hardware_aux.md) | [Foundation](./foundation_hardware_aux.md) — Privileged OS-bypass bootstrap primitives for NUMA thread pinning, cache-slice auditing, and HugePage allocation.
- [Hardware Shaper Docs](./hardware_shaper.md) | [Blueprint](./blueprint_hardware_shaper.md) | [Foundation](./foundation_hardware_shaper.md) — Core-local RDTSC-based outbound transmission pacer preventing micro-burst NIC/switch queue drops.
- [Wire Latency Monitor Docs](./wire_latency_monitor.md) | [Blueprint](./blueprint_wire_latency_monitor.md) | [Foundation](./foundation_wire_latency_monitor.md) — Wire-to-host latency reporting types and `msghdr` `SCM_TIMESTAMPING` NIC hardware timestamp extractor.
- [Non-Temporal Writer Docs](./non_temporal_writer.md) | [Blueprint](./blueprint_non_temporal_writer.md) | [Foundation](./foundation_non_temporal_writer.md) — Cache-bypassing non-temporal SIMD streaming stores in `slabflux::core` for sequential write-only traffic.

## 8. Design Strategies, Time & Streaming Primitives
- [Strategy Docs](./strategy.md) | [Blueprint](./blueprint_strategy.md) | [Foundation](./foundation_strategy.md) — Strongly typed `io_backend` enumeration decoupling domain logic from selectable I/O transports.
- [Stack Docs](./stack.md) | [Blueprint](./blueprint_stack.md) | [Foundation](./foundation_stack.md) — Minimalist user-space L2/L3 responder crafting inline ARP and ICMPv4 Echo replies over kernel-bypass NIC queues.
- [Clock Node Docs](./clock_node.md) | [Blueprint](./blueprint_clock_node.md) | [Foundation](./foundation_clock_node.md) — Deterministic `__rdtsc()` + Q32.32 fixed-point temporal generator emitting `sys::tick_event` without `std::chrono` syscalls.
- [Buffer Flush Docs](./buffer_flush.md) | [Blueprint](./blueprint_buffer_flush.md) | [Foundation](./foundation_buffer_flush.md) — x86-64 `force_lfb_drain()` memory-ordering barrier draining Write-Combining and Load/Store Fill Buffers.
- [Endian Math Docs](./endian.md) | [Blueprint](./blueprint_endian.md) | [Foundation](./foundation_endian.md) — Zero-syscall, `constexpr`-evaluable and SIMD-accelerated big-endian/host-endian byte-order translation.

## Source-Aligned Header Docs
- [Durable Ring Journal Docs](./durable_ring_journal.md) — Lock-free, wait-free ring journal storing `net::wire_frame_lsn<T>` entries for asynchronous persistence.
- [RIO Egress Docs](./rio_egress.md) — Windows-only (`_WIN32`/`_WIN64`) zero-copy Registered I/O outbound transmission engine with `RIOSend` batching.
- [RIO Ingress Docs](./rio_ingress.md) — Windows-only (`_WIN32`/`_WIN64`) zero-copy Registered I/O inbound harvester using `VirtualAlloc`-backed `ingress_slot` descriptors.
- [Vectorized Stream Dispatcher Docs](./vectorized_stream_dispatcher.md) — Compile-time-selected batching dispatchers amortizing atomics and store-forwarding stalls into downstream conduits.
- [XDP Shim Docs](./xdp_shim.md) — Zero-allocation, `noexcept` `inline` C++ abstraction layer over `libbpf` / `AF_XDP`.
