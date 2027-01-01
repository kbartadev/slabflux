# Foundation: nack_handler.hpp

**Header:** [`include/slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp)

## 1. Theoretical & Hardware Foundation

`nack_handler` fulfills Negative Acknowledgment (`nack_request`) retransmissions over Linux `io_uring` zero-copy sends while protecting the hot path against duplicate NACK storms and cache pollution.

1. **Overrun & Adaptive Squelch Guard**: Before touching the retransmission buffer, `on_nack_received` rejects requests for uncommitted future sequence numbers (`req.missing_lsn >= context_.horizon()`). For valid LSNs, it computes an adaptive squelch window from `dynamic_squelch_cycles_` (default `300'000` TSC cycles) plus `(clamped_dist << 8)` (where `LSN_distance` is clamped to `1ULL << 40` to prevent `uint64_t` overflow). Requests arriving within `adaptive_squelch` of `last_sent` (`__rdtsc()`) are dropped.
2. **Cache Demotion (`_mm_cldemote`)**: When `__CLDEMOTE__` is defined, `nack_handler` issues `_mm_cldemote` on `last_sent` and `frame` (falling back to `_mm_prefetch(..., _MM_HINT_T1)` otherwise) to demote retransmission metadata and payloads out of L1/L2 caches after squelching or queueing a send.
3. **Zero-Copy `io_uring` Submission**: When `buffer_.get(req.missing_lsn)` returns a valid frame, `nack_handler` acquires an SQE (`io_uring_get_sqe`), prepares a zero-copy send (`io_uring_prep_send_zc`), optionally binds `buffer_index_`, and wakes the kernel poller via `io_uring_submit` only if `IORING_SQ_NEED_WAKEUP` is set. `sync_barrier()` calls `io_uring_submit_and_wait(&ring_, 0)` to flush pending retransmissions.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp)
- **Verified Symbols:**
  - `slabflux::net::nack_request`: `uint64_t missing_lsn`, `uint32_t requester_id`.
  - `slabflux::net::nack_handler<FrameType, Window>`:
    - `sync_barrier() noexcept`
    - `on_nack_received(const nack_request& req, int client_fd)`
    - `dynamic_squelch_cycles_` (`uint64_t`, initialized to `300'000`).

## 3. References

1. **Intel Corporation**. *Intel Optimization Reference Manual*. (Cache demotion and `_mm_cldemote` behavior).
2. **Floyd, S., et al.** (1997). *A Reliable Multicast Framework for Light-weight Sessions and Application Level Framing*. IEEE/ACM Transactions on Networking.
