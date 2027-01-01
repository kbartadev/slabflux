# Foundation: Retransmission Buffer & NACK Handler

## 1. Theoretical & Hardware Foundation

The reliable retransmission path in `slabflux::net` couples a lock-free sliding-window frame cache (`retransmission_buffer`) with an `io_uring` zero-copy responder (`nack_handler`).

1. **Seqlock-Protected Windowed Storage**: `retransmission_buffer` indexes a power-of-two array of `retrans_slot`s via `lsn & (WindowSize - 1)`. Writers mark `published_lsn` with `BUSY_SENTINEL` (`0xFFFFFFFFFFFFFFFE`) and a `std::atomic_thread_fence(std::memory_order_release)` before copying `frame`, then publish `frame.sequence_id` with `std::memory_order_release`. Readers validate `v1 == lsn` and `v1 == v2` around a `std::atomic_thread_fence(std::memory_order_acquire)`.
2. **Adaptive Squelching & Zero-Copy Fulfillment**: `nack_handler` guards against future LSNs (`req.missing_lsn >= context_.horizon()`), suppresses duplicate NACKs within `dynamic_squelch_cycles_ + (clamped_dist << 8)` TSC cycles (`__rdtsc()`), submits valid frames via `io_uring_prep_send_zc`, and demotes `last_sent` and `frame` with `_mm_cldemote` (or `_mm_prefetch(..., _MM_HINT_T1)` fallback).

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/net/retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp)
  - [`include/slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp)
- **Verified Symbols:**
  - `slabflux::net::retransmission_buffer<FrameType, WindowSize>`: `retrans_slot`, `BUSY_SENTINEL`, `last_sent`, `insert`, `get`, `extract_burst`.
  - `slabflux::net::nack_request`: `missing_lsn`, `requester_id`.
  - `slabflux::net::nack_handler<FrameType, Window>`: `sync_barrier()`, `on_nack_received(const nack_request& req, int client_fd)`, `dynamic_squelch_cycles_`.

## 3. References

1. **Boehm, H.-J.** (2005). *Threads cannot be implemented as a library*. ACM SIGPLAN Notices. (SeqLock bounds and `memory_order_release`).
