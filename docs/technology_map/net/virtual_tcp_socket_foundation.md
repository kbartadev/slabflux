# Foundation: Virtual TCP Socket Abstraction

**Header:** [`include/slabflux/net/virtual_tcp_socket.hpp`](../../../include/slabflux/net/virtual_tcp_socket.hpp)

## 1. Theoretical & Hardware Foundation
A user-space, OS-bypass TCP stack communicates over pre-allocated packet buffers (`rte_mbuf` / DMA rings) and lock-free SPSC conduits rather than kernel file descriptors. `virtual_tcp_socket` provides a non-blocking, syscall-free façade over a `tcp_transmission_control_block` (TCB), preserving familiar socket operations (`connect`, `send`, `recv`, `close`) while enforcing protocol and hardware invariants:
- **Zero-Syscall Non-Blocking Backpressure:** Both `send()` and `recv()` operate directly on `spsc_ring_conduit` rings (`tx_egress_conduit`, `tx_unacked_ring`, `rx_stream_ring`). If the usable window (`min(cwnd - inflight, snd_wnd - inflight)`) is zero, `send()` returns `0` (`EWOULDBLOCK` equivalence) and enables `TEMP_FLAG_ZWP_ACTIVE` when `snd_wnd == 0`. If `rx_stream_ring` is empty, `recv()` returns `-1` while `can_receive()` holds, or `0` on EOF.
- **Effective MSS, TCP Options & SWS Avoidance:** Before segmenting outbound data, `send()` deducts anticipated TCP option overhead (12 bytes for timestamps if `ts_permitted`, plus 4 + 8 × SACK blocks if `sack_permitted`, padded to 4-byte alignment) from `min(mss_, remote_mss)` (defaulting to `536` if `opt_len >= current_mss`), and applies a sender-side Silly Window Syndrome (SWS) guard when `usable_window < effective_mss && usable_window < snd_wnd / 2` (bypassed when `inflight == 0` to prevent deadlock).
- **Direct Mbuf Framing & Software Checksum Fallback:** Each outbound chunk is copied into an `rte_pktmbuf_alloc(tcb_->tx_mbuf_pool)` slot prepared by `tcp_flow_engine::prepare_outbound`, checksummed via `tcp_wire_engine::compute_checksum` over IPv4 or IPv6 pseudo-headers, retained in `tx_unacked_ring`, and committed to `tx_egress_conduit`.
- **RFC 9293 Teardown Semantics:** `close()` emits `FLAG_RST` if unread data remains in `rx_stream_ring` or if the connection is still in `PHASE_SYN_SENT | PHASE_SYN_RCVD`; otherwise it transitions `PHASE_ESTABLISHED -> PHASE_FIN_WAIT1` or `PHASE_CLOSE_WAIT -> PHASE_LAST_ACK` with `FLAG_FIN` and dispatches control frames immediately.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/net/virtual_tcp_socket.hpp`](../../../include/slabflux/net/virtual_tcp_socket.hpp)
- **Dependencies:** [`tcp_flow_engine.hpp`](../../../include/slabflux/net/tcp_flow_engine.hpp), [`tcp_transmission_control_block.hpp`](../../../include/slabflux/net/tcp_transmission_control_block.hpp), [`tcp_wire_engine.hpp`](../../../include/slabflux/net/tcp_wire_engine.hpp), [`tcp_stream_fragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_fragmenter.hpp) (included/forward-declared, not invoked by `send()`).
- **Verified Symbols & Invariants:**
  - `slabflux::net::virtual_tcp_socket` — non-owning wrapper around `tcp_transmission_control_block* tcb_` with `uint16_t mss_{1460}` and `pending_psk_` (`lifetime`, `age_add`, `std::string_view ticket`).
  - `is_valid()`, `is_established()` (`PHASE_ESTABLISHED | PHASE_CLOSE_WAIT`), `can_receive()` (`PHASE_ESTABLISHED | PHASE_FIN_WAIT1 | PHASE_FIN_WAIT2`).
  - `get_remote_ipv4()`, `get_remote_ipv6(uint64_t out_ip[2])`.
  - `connect(uint32_t target_ip, uint16_t target_port)` and `connect_ipv6(const uint64_t target_ip[2], uint16_t target_port)` — allocate an `outbound_tcp_segment<1460>` + `rte_pktmbuf_alloc`, transition to `PHASE_SYN_SENT`, check `target_mac` (setting `TEMP_FLAG_ARP_WAIT` and releasing if unresolved), and commit `FLAG_SYN`.
  - `send(const char* buffer, size_t length) noexcept` — segments into `effective_mss` chunks into `tx_egress_conduit` and `tx_unacked_ring` (`spsc_ring_conduit<outbound_tcp_segment<1460>, 1024>`).
  - `recv(char* buffer, size_t max_length) noexcept` — peeks/consumes from `spsc_ring_conduit<char, 4096>*` (`rx_stream_ring`) and triggers `FLAG_ACK` window updates when free space crosses `mss` or `capacity / 2`.
  - `configure_tls_session_ticket(...)`, `get_pending_psk()`, `clear_pending_psk()`, `set_keepalive(bool enable)`, `close()`.

## 3. References
1. **Stevens, W. R.** (1990). *UNIX Network Programming*.
2. **Kalia, A., Kaminsky, M., & Andersen, D. G.** (2016). *FaSST: Fast, Scalable and Simple Distributed Transactions with Two-Sided (RDMA) Datagram RPCs*. USENIX OSDI.
