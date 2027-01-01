# Foundation: uring_egress.hpp

**Header:** [`include/slabflux/io/uring_egress.hpp`](../../../include/slabflux/io/uring_egress.hpp)

## 1. Theoretical & Hardware Foundation

`uring_egress` provides a dedicated zero-copy outbound transmission engine over `io_uring`. By pulling batches of pre-allocated frame pointers from an interconnect conduit (`TargetConduit`) and submitting `io_uring_prep_send` SQEs pointing directly at `raw_tcp_frame::data`, it avoids user-space buffer copies on the egress path.

To maximize throughput and bound in-flight descriptors:
- **Completions First:** Reclaiming CQEs at the start of `poll_egress()` frees `inflight_count_` capacity before popping new outbound work.
- **Branchless Lifecycle & Notification Filtering:** CQE flags are checked branchlessly: memory is returned to `mem_pool_` when `(flags & IORING_CQE_F_NOTIF) == 0`, and `inflight` is decremented when `(flags & IORING_CQE_F_MORE) == 0`.
- **SQPOLL & Doorbell Fusion:** Uses `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER` (with fallbacks) and issues `uring_shim::submit(&ring)` once per poll only when new SQEs were queued or `IORING_SQ_NEED_WAKEUP` is set via `::io_uring_smp_load_acquire(ring.sq.kflags)`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/uring_egress.hpp`](../../../include/slabflux/io/uring_egress.hpp)
- **Namespace:** `slabflux::io`
- **Primary Symbol:** `template <typename TargetConduit, typename PoolType, std::size_t TotalEntries = 512> class alignas(64) uring_egress`
- **Key Invariants & Implementation Details:**
  - **Ring Constraints:** `static_assert((TotalEntries & (TotalEntries - 1)) == 0)`; `MAX_BURST_SIZE = 32`.
  - **SQPOLL Initialization:** Attempts `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER` (`sq_thread_idle = 2000`), falling back to `IORING_SETUP_SQPOLL` and then `::io_uring_queue_init`.
  - **Hot-Path Loop (`SLAB_FORCE_INLINE void poll_egress() noexcept`):**
    - Drains CQEs via `::io_uring_peek_batch_cqe(&ring, cqes, MAX_BURST_SIZE)` and advances via `::io_uring_cq_advance`, releasing completed frames in batch to `mem_pool_`.
    - Pops up to `MAX_BURST_SIZE` items from `interconnect_conduit_`, supporting `extract_and_decouple`, `extract_via_subsumption`, raw pointers, `.get_address()`, and optional `validate_chrysalis()` checks.
    - Prepares `io_uring_prep_send(sqe, sock, raw->data, raw->payload_length, MSG_DONTWAIT)` with `user_data = reinterpret_cast<uint64_t>(raw)`. If `uring_shim::get_sqe(&ring)` returns `nullptr`, reverts remaining items via `conduit.revert_batch` or releases them to `mem_pool_`.

## 3. References

1. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Archives. (SQE batched submission mechanics).
2. **Stevens, W. R.** (2013). *UNIX Network Programming*. (UDP transmission bottlenecks).
