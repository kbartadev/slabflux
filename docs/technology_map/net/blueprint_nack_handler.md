# Blueprint: nack_handler.hpp

**Header:** [`include/slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp)

## 1. Architectural Role
`nack_handler` is the zero-allocation Negative Acknowledgment (NACK) fulfillment engine in `slabflux::net`. It receives `nack_request` queries for missing Logical Sequence Numbers (LSNs), guards against out-of-horizon requests, squelches duplicate retransmissions using an adaptive TSC cycle window, and submits zero-copy `io_uring_prep_send_zc` operations directly from a `retransmission_buffer`.

## 2. Core Components & API Quick-Reference
- **Struct**: `nack_request` (`namespace slabflux::net`)
  - `uint64_t missing_lsn`
  - `uint32_t requester_id`
- **Class**: `template<typename FrameType, size_t Window> class nack_handler` (`namespace slabflux::net`)
  - **Constructor**:
    - `nack_handler(retransmission_buffer<FrameType, Window>& buf, const slabflux::core::sf_node_ctx& ctx, struct io_uring& ring, int buf_idx = -1)`
  - **Methods**:
    - `void sync_barrier() noexcept` — calls `io_uring_submit_and_wait(&ring_, 0)` to ensure pending retransmissions are committed before buffer modification.
    - `void on_nack_received(const nack_request& req, int client_fd)`:
      1. **Overrun Guard**: Returns immediately if `req.missing_lsn >= context_.horizon()`.
      2. **Adaptive Squelch**: Computes `LSN_distance = context_.horizon() - req.missing_lsn`, clamps to `1ULL << 40`, and sets `adaptive_squelch = dynamic_squelch_cycles_ + (clamped_dist << 8)` (where `dynamic_squelch_cycles_` defaults to `300'000` TSC cycles).
      3. **Squelch Check**: Reads `now = __rdtsc()` and `last_sent = buffer_.last_sent(req.missing_lsn)`. If `now >= last_sent && now - last_sent < adaptive_squelch`, demotes/prefetches `&last_sent` and returns.
      4. **Zero-Copy Resend**: Fetches `const auto* frame = buffer_.get(req.missing_lsn)`. If non-null, acquires an SQE (`io_uring_get_sqe(&ring_)`), calls `io_uring_prep_send_zc(sqe, client_fd, frame, sizeof(*frame), 0, 0)` (setting `sqe->buf_index` if `buffer_index_ >= 0`), updates `last_sent = now`, demotes/prefetches `&last_sent` and `frame`, and calls `io_uring_submit(&ring_)` when `(*ring_.sq.kflags) & IORING_SQ_NEED_WAKEUP`.

## 3. Integration & Constraints
- **Cache Demotion Fallback**: Uses `_mm_cldemote` when `__CLDEMOTE__` is defined; otherwise falls back to `_mm_prefetch(..., _MM_HINT_T1)`.
- **Kernel & Hardware Dependencies**: Requires `<liburing.h>` (`io_uring_prep_send_zc`, `IORING_SQ_NEED_WAKEUP`) and x86 `__rdtsc()`.
- **Desync Behavior**: If `buffer_.get(req.missing_lsn)` returns `nullptr`, the frame has been evicted from the sliding window (critical desync) and no SQE is submitted.
- **Header**: [`include/slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp)
- **Sibling Docs**: [nack_handler.md](nack_handler.md), [foundation_nack_handler.md](foundation_nack_handler.md), [blueprint_retransmission_buffer.md](blueprint_retransmission_buffer.md), [blueprint_retransmission_nack.md](blueprint_retransmission_nack.md)
