# Foundation: Invariant-Driven TCP Flow Engine

**Header:** [`include/slabflux/net/tcp_flow_engine.hpp`](../../../include/slabflux/net/tcp_flow_engine.hpp)

## 1. Theoretical & Hardware Foundation
- **Bitmask Phase Encoding & Branchless Hot-Path Math:** Instead of deeply nested `switch/case` state trees, `tcp_flow_engine` represents connection state in `tcb.phase_mask`, enabling $O(1)$ bitwise `&` membership tests across active phases (e.g., `PHASE_ESTABLISHED | PHASE_FIN_WAIT1 | ...`). Key hot-path updates—such as duplicate-ACK counting (`(tcb.dup_acks + is_dup) * is_dup`) and AIMD congestion window advancement (`safe_cwnd + (is_ss * 1460u) + ((1 - is_ss) * ca_inc)`)—use branchless arithmetic.
- **Modular 32-Bit Sequence Arithmetic:** Sequence-window validation, SACK block bounds, unacked-ring consumption, and RFC 7323 PAWS timestamp checks use signed/unsigned 32-bit modular differences (`static_cast<int32_t>(host_seq - tcb.rcv_nxt)`, `tcb.snd_una - seg_end <= 0x7FFFFFFF`) to handle 32-bit sequence wrap-around without multi-branch range logic.
- **Zero-Allocation MBUF Wrapping & SPSC Rings:** `outbound_tcp_segment<MSS = 1460>` is aligned to `core::CACHE_LINE_SIZE` and wraps a DPDK `struct rte_mbuf*` directly, with `retain()` guarding against reference-count saturation (`>= 0xFF00`) and `set_payload_length()` zero-padding frames shorter than 60 bytes to prevent Etherleak (CVE-2003-0001). Unacknowledged segments and egress frames flow through wait-free `core::spsc_ring_conduit` rings.
- **Protocol & Middlebox Hardening:** Enforces RFC 5961 blind RST/SYN challenge-ACK defenses (rate-limited via `__rdtsc()` hysteresis in `trigger_challenge_ack`), TTL hop-count anomaly filtering (`|ttl_diff| > 6`), RFC 3168 ECN (`FLAG_ECE`/`FLAG_CWR`), RFC 6582 NewReno partial-ACK fast recovery, and receiver-side Silly Window Syndrome (SWS) hysteresis.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/net/tcp_flow_engine.hpp`](../../../include/slabflux/net/tcp_flow_engine.hpp)
- **Verified Symbols & Invariants:**
  - `enum slabflux::net::tcp_flags : uint8_t`: `FLAG_FIN`, `FLAG_SYN`, `FLAG_RST`, `FLAG_PSH`, `FLAG_ACK`, `FLAG_URG`, `FLAG_ECE`, `FLAG_CWR`.
  - `template <size_t MSS = 1460> struct alignas(core::CACHE_LINE_SIZE) slabflux::net::outbound_tcp_segment`: Wraps `struct rte_mbuf* mbuf` and `bool is_sacked`; provides `get_header()`, `get_payload(bool is_ipv6)`, `get_payload_length(bool is_ipv6)`, `set_payload_length(uint32_t len, bool is_ipv6)`, `retain()`, and `release()`.
  - `class slabflux::net::tcp_flow_engine`:
    - `trigger_challenge_ack(tcp_transmission_control_block& tcb)`: Caps challenge ACKs to 2 per ~1s (`3000000000ULL` TSC cycles).
    - `process_inbound(...)`: Validates sequence numbers, TTL, ECN, blind SYN/TIME_WAIT recycling, TCP options (MSS >= 536, WScale <= 14, SACK, Timestamps/PAWS), ACK/Fast Retransmit/NewReno/AIMD, RST (RFC 1337 `PHASE_TIME_WAIT` protection), in-order payload + OOO matrix insertion (`tcp_spatial_ooo_matrix`), and FIN transitions.
    - `prepare_outbound_header(...)` & `prepare_outbound(...)`: Encapsulates IPv4 (`raw_tcp_ipv4_frame`) or IPv6 (`raw_tcp_ipv6_frame`), computes SWS-clamped `rcv_wnd`, serializes options, and computes checksums via `tcp_wire_engine::compute_checksum`.
    - `dispatch_control_frames(tcp_transmission_control_block& tcb)`: Allocates from `tcb.tx_mbuf_pool`, tracks reliable `FLAG_SYN | FLAG_FIN` frames in `tx_unacked_ring`, and commits to `tx_egress_conduit`.

## 3. References
1. **Postel, J.** (1981). *Transmission Control Protocol*. RFC 793.
2. **Biagioni, A., et al.** (2001). *A purely functional implementation of a network stack*. ICFP.
3. **Handley, M., et al.** (2022). *TCP Congestion Control: A Systems Approach*. ACM SIGCOMM.
