# Foundation: TCP Routing Gateway Demultiplexer

**Header:** [`include/slabflux/net/tcp_gateway.hpp`](../../../include/slabflux/net/tcp_gateway.hpp)

## 1. Theoretical & Hardware Foundation
- **O(1) Spatial Hash TCB Table:** Instead of pointer-chasing through kernel hash-table chains or red-black trees, `tcp_gateway` pre-allocates a fixed array `tcbs_[1024]` of `tcp_transmission_control_block` entries and indexes it directly with `conn_id & 1023`, eliminating dynamic allocation and division instructions. Active connections verify the physical 4-tuple (`remote_ipv4`, `local_ipv4`, `remote_port`, `local_port`) to guard against hash collisions.
- **Stateless SYN-Cookie Flood Protection:** When a TCB is in `PHASE_LISTEN`, incoming pure `SYN` segments (with zero payload and non-multicast source MAC) are answered statelessly via `tcp_syn_cookie::generate` and `stateless_syn_ack` without allocating OOO matrices or mutating connection state until the peer returns a valid cookie `ACK` (`tcp_syn_cookie::validate`).
- **Zero-Copy Frame Bridging:** `on_raw_frame` validates L2/L3/L4 boundaries (rejecting IP options, LAND attacks, martian/multicast/broadcast sources, IP fragmentation, bad checksums, and illegal TCP flag combinations), computes `header_size = 14 + 20 + (data_offset_words * 4)`, runs `tcp_flow_engine::process_inbound`, and passes `payload_ptr + trim_offset` directly to `defragmenter_.on(app_frame)` via `inbound_stream_frame` without intermediate payload copies.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/net/tcp_gateway.hpp`](../../../include/slabflux/net/tcp_gateway.hpp)
- **Verified Symbols & Invariants:**
  - `template<typename Defragmenter> class alignas(core::CACHE_LINE_SIZE) slabflux::net::tcp_gateway`:
    - Fixed storage: `tcp_transmission_control_block tcbs_[1024]`, `core::mpsc_pool<tcp_spatial_ooo_matrix, 256> ooo_pool_`, `gateway_egress_`, `accept_queue_`, `tx_mbuf_pool_`.
    - Envelope types: `inbound_stream_frame`, `inbound_udp_frame`, `inbound_udp_ipv6_frame`.
    - `get_tcb(size_t conn_id)`: Returns `tcbs_[conn_id & 1023]`.
    - `stateless_syn_ack`, `stateless_syn_ack_ipv6`, `stateless_rst_ack`, `stateless_rst_ack_ipv6`: Construct stateless L2/L3/L4 control responses with `tcp_wire_engine::compute_checksum`.
    - `send_udp(...)`: Injects stateless IPv4 UDP frames up to 1472 bytes payload, zero-padding frames below 60 bytes.
    - `on_raw_frame(const char* data, size_t length, size_t conn_id, struct rte_mbuf* mbuf = nullptr)`: Dispatches IPv6 (`0x86DD`) to `on_raw_frame_ipv6`, UDP (`ip_protocol == 17`) to `defragmenter_.on_udp`, handles SYN cookies on `PHASE_LISTEN`, invokes `tcp_flow_engine::process_inbound`, drains contiguous OOO `rte_mbuf` segments from `tcp_spatial_ooo_matrix`, and flushes control frames via `tcp_flow_engine::dispatch_control_frames(tcb)`.
    - `poll_temporal(uint64_t current_time_ms)`: Sweeps `tcbs_[0..1023]` to clean up closed/listening MBUFs and drive `tcp_temporal_wheel::on_tick`.

## 3. References
1. **Rizzo, L.** (2012). *netmap: a novel framework for fast packet I/O*. USENIX ATC. (Demonstrates that the primary bottleneck in OS networking is the per-packet metadata allocation and routing lookup, not the copy itself).
2. **Belay, A., et al.** (2014). *IX: A Protected Dataplane Operating System for High Throughput and Low Latency*. OSDI. (Proofs on zero-copy demultiplexing directly from NIC queues to user-space connection tracking arrays).
