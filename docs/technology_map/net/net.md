# SlabFlux Net: Network Architecture (`slabflux/net/`)

## Background & Purpose
- **Why It Exists (The Problem):** Standard OS networking stacks and general-purpose C++ abstractions rely on kernel-space socket buffers, mutex-synchronized queues, heap-allocated per-packet objects, and virtual dispatch—all of which introduce non-deterministic tail latency, cache-line bouncing (false sharing), and syscall overhead incompatible with deterministic compute pipelines.
- **What It Is For & Where It Fits:** `slabflux/net/` is the user-space networking and transport layer of SlabFlux, bridging raw NIC/I/O rings (`io_uring` and sockets) with deterministic compute pipelines (`slabflux/compute/`, `slabflux/rte/`). It provides lock-free conduits (`network_conduit`), `O(1)` demultiplexing (`demux_gateway`), ingress/egress integrity shields (`bimodal_shield_wiring`, `egress_shield_wiring`), LSN retransmission (`retransmission_buffer`, `nack_handler`), and bounded-memory protocol engines (TCP, IPv4/IPv6 defragmentation, ARP/NDP, TLS 1.3, QUIC, HTTP/2). Use this module overview as the entry point to understand how SlabFlux isolates I/O jitter from core execution.

## 1. Architectural Overview
- **Namespace:** `slabflux::net`
- **Role:** Bridges raw I/O ingress/egress rings with deterministic compute pipelines. The module provides lock-free network conduits, O(1) demultiplexing gateways, hardware-validated ingress/egress integrity shields, reliable LSN retransmission/NACK recovery, and user-space TCP/IP/TLS/QUIC protocol engines.
- **Core Constraints:**
  - Zero dynamic heap allocation on packet processing hot paths.
  - Cache-line-isolated (`alignas(64)`) per-thread/per-direction state to prevent false sharing.
  - Explicit compile-time dispatch tables and `if constexpr` adapters in place of virtual dispatch on critical paths.

## 2. Data Structures & Memory Layout
Key structural components across `include/slabflux/net/`:
- **Demultiplexer (`demux_gateway.hpp`):**
  - `template <typename PipelineType, typename ContextType = slabflux::DummyContext> class demux_gateway` maintains a fixed `std::array<demux_func_t, 65536> jump_table_` for O(1) message-type dispatch.
  - `slabflux::core::execution::then_t<F>` provides a zero-overhead `operator|` pipe adapter for functional composition.
- **Ingress Shield Wiring (`bimodal_shield_wiring.hpp`):**
  - `template <typename ConduitType, typename T, typename Allocator> class bimodal_shield_wiring` isolates producer state in `struct alignas(64) ingress_state` (`compute_conduit_`, `mem_pool_`, `current_lsn_`).
- **Egress Shield Wiring (`egress_shield_wiring.hpp`):**
  - `template <typename ConduitType, typename T, typename EgressBackend> class egress_shield_wiring` isolates consumer state in `struct alignas(64) egress_state` (`compute_conduit_`, `nic_backend_`, `tapestry_`, `expected_lsn_`) and dispatches via `agnosia_sink_t aphasic_horizon_[256]`.
- **Retransmission & NACK Recovery (`retransmission_buffer.hpp`, `nack_handler.hpp`):**
  - `retransmission_buffer<FrameType, WindowSize>` stores a power-of-two array `alignas(64) retrans_slot slots_[WindowSize]` with per-slot atomic `published_lsn` seqlock versioning and `alignas(64) uint64_t last_sent_tsc`.
  - `nack_handler<FrameType, Window>` binds `retransmission_buffer`, `slabflux::core::sf_node_ctx`, and `struct io_uring` for zero-copy `io_uring_prep_send_zc` retransmission.

## 3. Algorithms & Invariants
- **O(1) Jump-Table Demultiplexing (`demux_gateway`):** Maps 16-bit protocol/message identifiers directly into `jump_table_[65536]`, avoiding branch-heavy switch chains.
- **Bimodal Ingress Validation (`bimodal_shield_wiring::on_raw_frame`):** Casts incoming NIC buffers to `slabflux::compute::sovereign_signal<T>*` and invokes `validate_and_vaporize()`; invalid frames are immediately returned to `mem_pool_->free(raw_network_buffer)` before reaching the compute conduit.
- **Aphasic Egress Fencing (`egress_shield_wiring`):** Validated payloads execute `execute_valid_transmission` (`nic_backend_->transmit(payload)`), while corrupted payloads route through `execute_void_transmission`, recording anomalies into `security::semiotic_tapestry` when attached instead of transmitting onto the wire.
- **User-Space Protocol Stack:** `tcp_flow_engine.hpp`, `tcp_spatial_ooo_matrix.hpp`, `tcp_temporal_wheel.hpp`, `tcp_syn_cookie.hpp`, `ip_spatial_defragmenter.hpp`, `ip_spatial_defragmenter_ipv6.hpp`, `arp_matrix.hpp`, `ndp_matrix.hpp`, `tls_13_handshake.hpp`, and `quic_engine.hpp` implement bounded-memory packet/connection state machines.

## 4. Public API & Usage
Core module headers in `namespace slabflux::net`:
- `network_conduit.hpp`, `demux_gateway.hpp`, `bimodal_shield_wiring.hpp`, `egress_shield_wiring.hpp`
- `retransmission_buffer.hpp`, `nack_handler.hpp`
- `tcp_flow_engine.hpp`, `tcp_gateway.hpp`, `tcp_retransmit_timer.hpp`, `tcp_wire_engine.hpp`

## 5. Headers & Related Docs
- **Headers:** [`include/slabflux/net/`](../../../include/slabflux/net/)
- **Related Docs:**
  - [Network Index](./net.index.md)
  - [Network Conduit](./network_conduit.md)
  - [Demux Gateway](./demux_gateway.md)
  - [Bimodal Shield Wiring](./bimodal_shield_wiring.md)
  - [Egress Shield Wiring](./egress_shield_wiring.md)
  - [Retransmission & NACK Flow](./retransmission_nack.md)
