# SLABFLUX Networking Technology Map: Index

**Why it exists:** The `net` subsystem eliminates kernel network-stack overhead, heap allocations, and unpredictable branching by implementing zero-copy framing, lock-free inter-thread conduits, hardware-validated integrity shields, LSN retransmission, and a user-space TCP/IP/TLS/QUIC stack.
**How it fits into SlabFlux:** It forms the I/O boundary between physical NICs (via DPDK RSS, `io_uring`, or AF_XDP) and the deterministic compute pipelines, demultiplexing ingress bytes in `O(1)` time, protecting the core from backpressure, and scattering replicated state across peers.

## 1. Core Architecture & Wire Protocols
- [Network Architecture Docs](./net.md) | [Blueprint](./blueprint_net.md) | [Foundation](./foundation_net.md) — Overview of `slabflux::net`, its zero-allocation hot-path constraints, and key subsystem components.
- [Transport Base Docs](./transport.md) | [Blueprint](./blueprint_transport.md) | [Foundation](./foundation_transport.md) — Cache-aligned framing, session windows, and SIMD L7 parsing primitives under `slabflux/transport/`.
- [Wire Protocol Docs](./wire_protocol.md) | [Blueprint](./blueprint_wire_protocol.md) | [Foundation](./foundation_wire_protocol.md) — Packed binary ingress/egress envelopes (`wire_header`, `raw_tcp_frame`, `raw_egress_packet`) for DMA/SHM pools.
- [Wire Frame LSN Docs](./wire_frame_lsn.md) | [Blueprint](./blueprint_wire_frame_lsn.md) | [Foundation](./foundation_wire_frame_lsn.md) — Cache-aligned `wire_frame_lsn<Payload>` envelope embedding a 64-bit LSN and ingress timestamp.

## 2. Ingress & Gateways
- [Server Ingress Docs](./server_ingress.md) | [Blueprint](./blueprint_server_ingress.md) | [Foundation](./foundation_server_ingress.md) — `io_uring` CQE reaping engine assigning authoritative LSNs and TSC timestamps to inbound frames.
- [Baremetal Gateway Docs](./gateway.md) | [Blueprint](./blueprint_gateway.md) | [Foundation](./foundation_gateway.md) — Zero-allocation, non-virtual gateway pattern using template parameterization and batch prefetching.
- [Demux Gateway Docs](./demux_gateway.md) | [Blueprint](./blueprint_demux_gateway.md) | [Foundation](./foundation_demux_gateway.md) — `O(1)` branchless protocol dispatcher using a 65,536-entry jump table indexed by 16-bit wire tags.
- [TCP Stream Defragmenter Docs](./tcp_stream_defragmenter.md) | [Blueprint](./blueprint_tcp_stream_defragmenter.md) | [Foundation](./foundation_tcp_stream_defragmenter.md) — Per-connection 512 KB sliding-buffer reassembly engine driving incremental L7 parsers.

## 3. Conduits & Zero-Copy Fencing
- [Network Conduit Docs](./network_conduit.md) | [Blueprint](./blueprint_network_conduit.md) | [Foundation](./foundation_network_conduit.md) — Wait-free, cache-line-fenced pointer ring buffer with shadow-cached indices for cross-core transfer.
- [Bimodal Shield Wiring Docs](./bimodal_shield_wiring.md) | [Blueprint](./blueprint_bimodal_shield_wiring.md) | [Foundation](./foundation_bimodal_shield_wiring.md) — I/O ingress wiring combining Tier 1 SRF fencing with Tier 2 ACI envelopes for conduit handoff.
- [Egress Shield Wiring Docs](./egress_shield_wiring.md) | [Blueprint](./blueprint_egress_shield_wiring.md) | [Foundation](./foundation_egress_shield_wiring.md) — Egress consumer wiring validating `autotelic_chrysalis<T>` via AVX-512 BITALG before NIC transmission.
- [Autologous Isomorphism Docs](./autologous_isomorphism.md) | [Blueprint](./blueprint_autologous_isomorphism.md) | [Foundation](./foundation_autologous_isomorphism.md) — Lock-free 64-byte integrity envelope using AVX-512 `VPCONFLICTD` against an ephemeral sequence clock.

## 4. Retransmission & State Archival
- [Retransmission Buffer Docs](./retransmission_buffer.md) | [Blueprint](./blueprint_retransmission_buffer.md) | [Foundation](./foundation_retransmission_buffer.md) — `O(1)` power-of-two circular LSN archive with per-slot seqlocks for lock-free NACK lookups.
- [NACK Handler Docs](./nack_handler.md) | [Blueprint](./blueprint_nack_handler.md) | [Foundation](./foundation_nack_handler.md) — Adaptive, squelched `io_uring` zero-copy retransmission responder with cache demotion (`_mm_cldemote`).
- [Retransmission NACK Flow Docs](./retransmission_nack.md) | [Blueprint](./blueprint_retransmission_nack.md) | [Foundation](./foundation_retransmission_nack.md) — End-to-end integration of `retransmission_buffer` and `nack_handler` for UDP/multicast recovery.
- [State Streamer Docs](./state_streamer.md) | [Blueprint](./blueprint_state_streamer.md) | [Foundation](./foundation_state_streamer.md) — Asynchronous `io_uring` `SQPOLL` + `O_DIRECT` cold-standby archiver streaming state segments to NVMe.

## Components & Additional References
- [TCP Flow Engine Docs](./tcp_flow_engine.md) | [Foundation](./tcp_flow_engine_foundation.md) — `O(1)` branchless bitmask TCP state machine replacing nested `switch/case` transitions.
- [TCP Gateway Docs](./tcp_gateway.md) | [Foundation](./tcp_gateway_foundation.md) — Spatial-hash (`& 1023`) TCB demultiplexer bridging raw L2/L3 acquisition to virtual sockets.
- [TCP OS Bypass Foundation](./tcp_os_bypass_foundation.md) — Theoretical foundation for lock-free ARP, AVX-512 envelope integrity, and EWMA load shedding.
- [TCP Retransmit Timer Docs](./tcp_retransmit_timer.md) | [Foundation](./tcp_retransmit_timer_foundation.md) — Integer-only RFC 6298 Jacobson/Karels RTT/RTO estimator evaluated during temporal polling.
- [TCP Wire Engine Docs](./tcp_wire_engine.md) | [Foundation](./tcp_wire_engine_foundation.md) — Contiguous 64-byte-aligned Ethernet II / IPv4 / TCP header overlay (`raw_tcp_ipv4_frame`).
- [Virtual TCP Listener Docs](./virtual_tcp_listener.md) | [Foundation](./virtual_tcp_listener_foundation.md) — Zero-syscall passive TCP listener backed by a wait-free SPSC `connection_id` backlog ring.
- [Virtual TCP Socket Docs](./virtual_tcp_socket.md) | [Foundation](./virtual_tcp_socket_foundation.md) — User-space POSIX-like socket facade mapping congestion/receive windows directly to stream fragmentation.

## Source-Aligned Header Docs
- [ARP Matrix Docs](./arp_matrix.md) — Lock-free `O(1)` open-addressed IPv4-to-MAC resolution table with per-entry seqlocks.
- [Backpressure Monitor Docs](./backpressure_monitor.md) — Preemptive `load_shedding_router` shedding ingress packets via egress occupancy and TSC velocity.
- [Delta Broadcaster Docs](./delta_broadcaster.md) — Single-writer state-diffing broadcaster scattering only modified 64-byte chunks as `wire_frame_lsn`.
- [Delta Compressor Docs](./delta_compressor.md) — Stateless AVX-512 utility emitting `delta_block` records for changed 64-byte state segments.
- [HKDF SHA-256 Docs](./hkdf_sha256.md) — Zero-allocation SHA-256, HMAC-SHA256, and HKDF-SHA256 (`Expand-Label`) key derivation engine.
- [HTTP/2 Parser Docs](./http2_parser.md) — Stateful binary HTTP/2 parser transcoding frames directly into HTTP/1.1 event structures.
- [IP Spatial Defragmenter Docs](./ip_spatial_defragmenter.md) — Zero-allocation IPv4 datagram reassembly matrix using spatial hashing and `thread_local` staging.
- [IP Spatial Defragmenter IPv6 Docs](./ip_spatial_defragmenter_ipv6.md) — Zero-allocation IPv6 Fragment Header reassembler with 64 KB overlap-detection bitmasks.
- [Multicast Egress Docs](./multicast_egress.md) — Non-blocking `io_uring` UDP IPv4/IPv6 multicast broadcaster for `wire_frame_lsn` frames.
- [NDP Matrix Docs](./ndp_matrix.md) — Lock-free `O(1)` IPv6-to-MAC Neighbor Discovery table with cache-line-aligned seqlock entries.
- [Network Conduit Virtual Docs](./network_conduit_virtual.md) — Typed L7 event conduit adapting `virtual_tcp_socket` over an SPSC TX ring and aligned RX buffer.
- [Networked Replicator Docs](./networked_replicator.md) — Zero-copy `io_uring_prep_send_zc` log scatterer for up to 16 peers with `quorum_matrix` tracking.
- [Nexus Connector Docs](./nexus_connector.md) — Hot-path bridge linking `wire_frame_lsn` ingress to the durability journal, `hole_puncher`, and SIMD lanes.
- [QUIC Engine Docs](./quic_engine.md) — Zero-allocation RFC 9000 QUIC UDP demultiplexer hooking into `matrix_nexus`.
- [Raw ARP Frame Docs](./raw_arp_frame.md) — Packed 64-byte Ethernet II + IPv4 ARP physical memory layout.
- [Raw TCP IPv6 Frame Docs](./raw_tcp_ipv6_frame.md) — Packed 128-byte Ethernet II + IPv6 + TCP physical header overlay for DMA/DPDK mbufs.
- [Raw UDP IPv4 Frame Docs](./raw_udp_ipv4_frame.md) — Packed 42-byte Ethernet II + IPv4 + UDP physical header overlay for zero-copy packet I/O.
- [Raw UDP IPv6 Frame Docs](./raw_udp_ipv6_frame.md) — Packed 64-byte-aligned Ethernet II + IPv6 + UDP physical header overlay.
- [RSS Orchestrator Docs](./rss_orchestrator.md) — DPDK TCP 4-tuple RSS configurator pinning `matrix_nexus` event loops to isolated worker lcores.
- [Snapshot Sync Docs](./snapshot_sync.md) — Legacy (`@deprecated`) `io_uring` bulk slab transfer prototype for critical desync recovery.
- [TCP Spatial OOO Matrix Docs](./tcp_spatial_ooo_matrix.md) — Zero-allocation 64 KB out-of-order TCP reassembly matrix using an 8 KB presence bitmask.
- [TCP SYN Cookie Docs](./tcp_syn_cookie.md) — Hardware AES-NI CBC-MAC TCP SYN cookie generator and validator (RFC 4987) for IPv4/IPv6.
- [TCP Temporal Wheel Docs](./tcp_temporal_wheel.md) — Inline per-tick orchestrator evaluating RTO, idle CWND decay, and TCP timers inside `matrix_nexus`.
- [TLS 13 Handshake Docs](./tls_13_handshake.md) — Zero-allocation in-place TLS 1.3 `ClientHello` parser populating `tls_client_hello_info` views.
- [Virtual TCP Acceptor Docs](./virtual_tcp_acceptor.md) — SPSC accept-queue consumer wrapping established TCBs into `virtual_tcp_socket` for L7 handlers.
- [Virtual TLS Socket Docs](./virtual_tls_socket.md) — AES-NI/PCLMULQDQ TLS 1.3/QUIC AES-128-GCM record layer wrapping `virtual_tcp_socket`.
- [Virtual UDP Socket Docs](./virtual_udp_socket.md) — Zero-allocation OS-bypass UDP socket forwarding IPv4/IPv6 datagrams to stateless gateways.

## Additional Components
- [Mesh Router Docs](./mesh_router.md) — `O(1)` branchless node-to-node event switch redirecting invalid `target_node_id`s to a black-hole conduit.
- [Network Replicator Docs](./network_replicator.md) — Zero-copy `io_uring_prep_send_zc` log scatterer supporting up to 32 follower file descriptors.
