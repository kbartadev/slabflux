# SlabFlux Net: TCP Temporal Wheel ([`slabflux/net/tcp_temporal_wheel.hpp`](../../../include/slabflux/net/tcp_temporal_wheel.hpp))

## 1. Architectural Overview
Conventional TCP stacks rely on background timer threads, kernel timer wheels, or heap-allocated timer queues to track retransmissions, delayed ACKs, and keep-alives. Touching connection state from a separate timer thread introduces cross-thread synchronization, wakeup jitter, and L1/L2 cache misses.

Within `slabflux::net`, `tcp_temporal_wheel` replaces background retransmit timer threads with a stateless, holistic inline temporal evaluator (`on_tick()`). Invoked directly from the `matrix_nexus::poll_and_execute` mesh on the core owning the active `tcp_transmission_control_block` (TCB) and `rto_tracker`, it evaluates RTO/CWND idle decay, delayed ACKs, zero-window probes, 2MSL `TIME_WAIT` cleanup, keep-alive probes, and ARP resolution timeouts in a single pass—with zero scheduling overhead, L1 cache adjacency, and direct publication of retransmissions into `tx_egress_conduit`.

## 2. Data Structures, Memory Layout & Alignment
`tcp_temporal_wheel` is a stateless utility class containing no member fields. All per-connection temporal state (deadlines, retry counters, `phase_mask`, `temporal_flags`, `flags_pending`, and SPSC ring pointers) resides inside the caller-supplied `tcp_transmission_control_block` and `rto_tracker` instances.

## 3. Algorithms, Concurrency & Invariants
`on_tick()` executes on the single-threaded core owning the TCB and its SPSC conduits (`tx_unacked_ring` and `tx_egress_conduit` of type `core::spsc_ring_conduit<outbound_tcp_segment<1460>, 1024>*`). If `tcb.phase_mask == PHASE_CLOSED`, the function returns immediately. Otherwise, it evaluates six temporal state machines in sequence:

1. **Retransmission Timeout (RTO) & CWND Idle Decay**:
   - When unacknowledged flight exists (`tcb.snd_una != tcb.snd_nxt`), `tcb.idle_start_ms` is cleared. If `rto_deadline_tsc == 0`, the deadline is armed to `current_time_ms + tcp_retransmit_timer::extract_rto_boundary(tcb)`.
   - On expiration (`current_time_ms >= rto_deadline_tsc`):
     - If `tcb.rto_retries >= 15` (RFC 1122 RTO exhaustion), the connection is aborted (`PHASE_CLOSED`, `flags_pending |= FLAG_RST`).
     - Otherwise, `rto_retries` increments, `ssthresh` is halved with a floor of `2920u` bytes, `cwnd` resets to `1460u`, `dup_acks` resets to `0`, `rto_deadline_tsc` is re-armed with exponential backoff via `extract_rto_boundary(tcb)`, and `TEMP_FLAG_RETRANSMIT` is set.
     - All peeked slots in `tx_unacked_ring` have `is_sacked` cleared (RFC 2018), and the head unacknowledged segment (`get_peek_slot(0)`) is retained into `tx_egress_conduit` (`get_reserved_slot(0)`). If `retain()` fails, the connection is aborted with `PHASE_CLOSED` and `FLAG_RST`. Otherwise, `tcp_ack`, scaled `tcp_window` (clamped to `65535`), IPv4 header checksum, and TCP pseudo-header checksum are recomputed via `tcp_wire_engine::compute_checksum`, and `egress->commit_n(1)` publishes the retransmission.
   - When flight is empty (`snd_una == snd_nxt`), `rto_deadline_tsc` is disarmed (`0`), and if `cwnd > 1460u * 10` after idling for at least `std::max<uint32_t>(tracker.rto, 200u)` ms, `cwnd` decays back to Initial Window 10 (`1460u * 10`, RFC 5681).

2. **Delayed ACK Trigger**:
   - When `TEMP_FLAG_ACK_PENDING` is set, `delayed_ack_deadline_tsc` is armed to `current_time_ms + 200` ms. On expiration, `TEMP_FLAG_ACK_PENDING` is cleared, `flags_pending |= FLAG_ACK` is raised, and the deadline is reset to `0`.

3. **Zero-Window Probes (Persistence Timer)**:
   - When `tcb.snd_wnd == 0` and either flight is non-empty or `TEMP_FLAG_ZWP_ACTIVE` is set, the persistence timer is armed for `1000` ms (`zwp_retries = 0`).
   - On expiration, if `tcb.zwp_retries >= 5` (~25 s total window lock), the connection is aborted (`PHASE_CLOSED`, `FLAG_RST`). Otherwise, `zwp_retries` increments, `flags_pending |= FLAG_ACK` and `control_payload_len = 1` trigger a 1-byte probe, and the next deadline is capped at `+5000` ms.

4. **TIME_WAIT / Orphan Connection Timeout (2MSL)**:
   - For `PHASE_TIME_WAIT`, `PHASE_FIN_WAIT2`, or `PHASE_CLOSING`, `time_wait_deadline_tsc` is armed to `current_time_ms + 60000` (60 s). On expiration, `phase_mask` transitions to `PHASE_CLOSED` and `time_wait_deadline_tsc` resets to `0`.

5. **Keep-Alive Probe**:
   - When `TEMP_FLAG_KEEPALIVE` is set in `PHASE_ESTABLISHED` and flight is empty (`snd_una == snd_nxt`), `keepalive_deadline_tsc` is armed to `current_time_ms + 7200000` (2 hours).
   - On expiration, if `tcb.keepalive_retries >= 9`, the connection is aborted (`PHASE_CLOSED`, `FLAG_RST`). Otherwise, `keepalive_retries` increments, `FLAG_ACK` and `TEMP_FLAG_KEEPALIVE_PROBE` are set, and the next probe is scheduled for `+75000` ms (75 s). Active flight resets the timer and retry counter.

6. **ARP Resolution Timeout**:
   - When `TEMP_FLAG_ARP_WAIT` is set, `rto_deadline_tsc` is armed to `current_time_ms + 3000` (3 s). On expiration, `phase_mask` transitions to `PHASE_CLOSED`, `TEMP_FLAG_ARP_WAIT` and `rto_deadline_tsc` are cleared, and all pending segments in `tx_unacked_ring` are released and consumed.

## 4. Public API & Signatures
```cpp
namespace slabflux::net {
    class tcp_temporal_wheel {
    public:
        static SLAB_HOT void on_tick(
            uint64_t current_time_ms,
            tcp_transmission_control_block& tcb,
            rto_tracker& tracker
        ) noexcept;
    };
}
```
- `on_tick`: Evaluates all six TCP timers inline for `tcb` at `current_time_ms` using `tracker` for RTO bounds. Marked `SLAB_HOT` and `noexcept`.

## 5. Internal Dependencies
- [`slabflux/net/tcp_transmission_control_block.hpp`](../../../include/slabflux/net/tcp_transmission_control_block.hpp)
- [`slabflux/net/tcp_retransmit_timer.hpp`](../../../include/slabflux/net/tcp_retransmit_timer.hpp)
