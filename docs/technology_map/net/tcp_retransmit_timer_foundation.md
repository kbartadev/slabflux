# Foundation: TCP Retransmit Timer & Congestion Matrix

**Header:** [`include/slabflux/net/tcp_retransmit_timer.hpp`](../../../include/slabflux/net/tcp_retransmit_timer.hpp)

## 1. Theoretical & Hardware Foundation
- **Tick-Driven Synchronous RTO Evaluation:** Instead of OS-level timer interrupts or `timerfd`/`epoll_wait` wakeups, `tcp_retransmit_timer::on_temporal_tick` evaluates retransmission deadlines synchronously on the hot path against the caller-supplied `current_time_tsc` timestamp.
- **Integer-Only Jacobson/Karels & Karn's Algorithm:** With `USE_OTSP_MANIFOLD = false`, `record_coordinate` and `record_ack_rtt` implement RFC 6298 / Jacobson-Karels RTT estimation using signed/unsigned 64-bit integer shifts (`err >> 3` for $g = 1/8$, `var_err >> 2` for $h = 1/4$, and `srtt + (rttvar << 2)` for RTO), avoiding floating-point arithmetic. Karn's Rule 1 skips RTT sampling when `TEMP_FLAG_RETRANSMIT` is set, and Karn's Rule 2 (`extract_rto_boundary`) enforces a `200ULL` ms minimum floor (`RTO_MIN_MS`) and exponential backoff (`rto << std::min(rto_retries, 6u)`).
- **Zero-Allocation Window Aliasing & Horizon Rollback:** `tcp_congestion_matrix::sync_receive_window` maps available receive buffer capacity directly into `tcb.rcv_wnd` (clamped to `65535`). On RTO expiration, `on_temporal_tick` caps retries at `15` (closing the connection with `FLAG_RST` thereafter), halves `ssthresh` (floored at `2920u`), resets `cwnd` to `1460u`, and rolls `tcb.snd_nxt` back to `tcb.snd_una` with `TEMP_FLAG_RETRANSMIT`.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/net/tcp_retransmit_timer.hpp`](../../../include/slabflux/net/tcp_retransmit_timer.hpp)
- **Verified Symbols & Invariants:**
  - `struct slabflux::net::rto_tracker`: Overlay containing `uint64_t srtt`, `uint64_t rttvar`, `uint32_t rto`.
  - `class slabflux::net::tcp_congestion_matrix`:
    - `sync_receive_window(tcp_transmission_control_block& tcb, size_t available_rx_capacity)`: Sets `tcb.rcv_wnd = min(available_rx_capacity, 65535)`.
  - `class slabflux::net::tcp_retransmit_timer`:
    - Constants: `KARN_BACKOFF_MASK = 0xE0`, `KARN_BACKOFF_SHIFT = 5`, `RTO_MIN_MS = 200ULL`, `USE_OTSP_MANIFOLD = false`.
    - `record_coordinate(tcp_transmission_control_block& tcb, uint64_t t_tx, uint64_t t_rx, uint32_t seq_rx)`: Updates `tcb.srtt` and `tcb.rttvar` when `!(tcb.temporal_flags & TEMP_FLAG_RETRANSMIT)`.
    - `record_ack_rtt(rto_tracker& tracker, uint64_t delta_t)`: Updates `tracker.srtt`, `tracker.rttvar`, and `tracker.rto`.
    - `extract_rto_boundary(const tcp_transmission_control_block& tcb)`: Returns `1000ULL` when `tcb.srtt == 0`, otherwise `max(srtt + (rttvar << 2), RTO_MIN_MS) << min(rto_retries, 6u)`.
    - `on_temporal_tick(uint64_t current_time_tsc, tcp_transmission_control_block& tcb)`: Arms `rto_deadline_tsc`, handles RTO expiration up to `15` retries, updates `ssthresh`/`cwnd`, and rolls back `snd_nxt = snd_una`.

## 3. References
1. **Paxson, V., & Allman, M.** (2000). *Computing TCP's Retransmission Timer*. RFC 6298. (The authoritative, integer-optimized algorithm for calculating network variance without floating point math).
2. **Jacobson, V.** (1988). *Congestion avoidance and control*. ACM SIGCOMM. (The seminal paper establishing how TCP sliding windows can organically map to internal router/memory capacities).
