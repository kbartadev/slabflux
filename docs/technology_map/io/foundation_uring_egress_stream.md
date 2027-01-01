# Foundation: uring_egress_stream.hpp

**Header:** [`include/slabflux/io/uring_egress_stream.hpp`](../../../include/slabflux/io/uring_egress_stream.hpp)

## 1. Theoretical & Hardware Foundation

`uring_egress_stream` decouples direct `dispatch()` calls from batched completion reclamation and kernel doorbells on a single `io_uring` instance. Callers enqueue `EventType*` buffers directly into the submission queue via `io_uring_prep_send(..., MSG_DONTWAIT)` without immediately triggering a syscall, then invoke `flush_doorbell()` to submit the accumulated batch and `poll_completions()` to reclaim finished buffers.

The ring is initialized with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to a specified kernel CPU core (`cq_entries = 8192`, 4096 SQ entries) with fallbacks. An `alignas(64) std::atomic<std::size_t> inflight_` counter tracks outstanding SQEs using `std::memory_order_relaxed`, while CQE processing filters `IORING_CQE_F_NOTIF` and `IORING_CQE_F_MORE` branchlessly before returning buffers to `memory_pool`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/uring_egress_stream.hpp`](../../../include/slabflux/io/uring_egress_stream.hpp)
- **Namespace:** `slabflux::io`
- **Primary Symbol:** `template <typename PoolType> struct alignas(64) uring_egress_stream`
- **Key Invariants & Implementation Details:**
  - **Type Alias & State:** `EventType = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>`; `alignas(64) std::atomic<std::size_t> inflight_{0}`.
  - **Initialization:** Configures `io_uring_params` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (`sq_thread_cpu = kernel_cpu_core`, `cq_entries = 8192`) and 4096 SQ entries, falling back to `IORING_SETUP_SQPOLL` and then `0`.
  - **Dispatch (`SLAB_FORCE_INLINE bool dispatch(EventType* req, std::size_t len) noexcept`):** Acquires an SQE via `uring_shim::get_sqe(&ring)`, resolves `req->raw_buffer` / `req->data` / `req`, prepares `io_uring_prep_send(sqe, socket_fd_, buf_ptr, len, MSG_DONTWAIT)`, increments `inflight_` (`std::memory_order_relaxed`), or releases `req` back to `memory_pool` on SQE exhaustion.
  - **Doorbell & Completion Polling:** `flush_doorbell()` calls `uring_shim::submit(&ring)`. `poll_completions()` drains CQEs in batches of 32 (`uring_shim::peek_batch_cqe`), advances CQ (`::io_uring_cq_advance`), releases buffers in batch (`pool.release_batch` or `pool.release`), decrements `inflight_`, and wakes SQPOLL if `::io_uring_smp_load_acquire(r.sq.kflags) & IORING_SQ_NEED_WAKEUP`.

## 3. References

1. Axboe, Jens. "Efficient IO with io_uring", Oracle, 2019.
2. Linux man-pages. "io_uring_prep_send(3) - prepare a send request".
