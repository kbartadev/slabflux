# Foundation: uring_ingress.hpp

**Header:** [`include/slabflux/io/uring_ingress.hpp`](../../../include/slabflux/io/uring_ingress.hpp)

## 1. Theoretical & Hardware Foundation

`uring_ingress` implements a Linux `io_uring` network ingress boundary using kernel-managed provided buffer rings and `SQPOLL` submission:

- **SQPOLL & Single-Issuer Ring Configuration:** The `io_uring` instance is initialized with `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER` (`sq_thread_idle = 2000`), allowing the kernel submission poller thread to consume SQEs without per-batch `io_uring_enter` syscalls unless `IORING_SQ_NEED_WAKEUP` is observed via `::io_uring_smp_load_acquire(ring.sq.kflags)`.
- **Provided Buffer Ring & Pre-Populated Memory:** `setup_provided_buffer_ring()` allocates a 4096-byte-aligned `io_uring_buf_ring` via `::posix_memalign` and a contiguous buffer pool via `::mmap` with `MAP_POPULATE` (pre-faulting pages to avoid minor page faults on the hot path). Each `BUFFER_STRIDE` (`2048` bytes) slot is registered under `BGID_INGRESS` (`1`) with its DMA target offset to `offsetof(transport::raw_tcp_frame, data)`.
- **Multishot Receive & CQE Drain-Until-Dry:** `prime_multishot_receive()` arms a persistent `IORING_OP_RECV` multishot SQE with `IOSQE_BUFFER_SELECT`. `poll_ingress()` drains CQEs in bursts of up to `MAX_BURST_SIZE` (`32`), issues `_mm_prefetch(..., _MM_HINT_T0)` for the next CQE's buffer (`bid << 11`) to hide memory latency, packs `core::tagged_pointer::pack(bid, frame)` tokens, advances the CQ in bulk (`::io_uring_cq_advance`), and pushes the batch to `conduit_`.
- **Backpressure Recycling & Auto-Reprime:** Any tokens not accepted by `conduit_.push_batch` are immediately returned to `ibr_` via `release_ingress_buffers_internal`. If a multishot receive terminates (`res <= 0 && res != -EAGAIN`) while `running_sentinel_` remains set, `poll_ingress()` re-primes the multishot SQE.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/uring_ingress.hpp`](../../../include/slabflux/io/uring_ingress.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::io`):**
  - `template <typename TargetConduit, std::size_t TotalEntries = 512> class alignas(64) uring_ingress` — Enforces power-of-2 ring size via `static_assert((TotalEntries & (TotalEntries - 1)) == 0)`.
  - `BUFFER_STRIDE = 2048`, `BGID_INGRESS = 1`, `MAX_BURST_SIZE = 32` — Buffer stride, buffer group ID, and CQE batch size.
  - `is_sqpoll_active() const noexcept` — Checks `(ring_.flags & IORING_SETUP_SQPOLL) != 0`.
  - `poll_ingress() noexcept` — Drains CQEs via `uring_shim::peek_batch_cqe`, prefetches with `_mm_prefetch`, populates `transport::raw_tcp_frame` (`payload_length`, `connection_id`), pushes `core::tagged_pointer` (with optional `embed_symmetry` / `anchor_to_lightcone`), and handles backpressure buffer recycling and `IORING_SQ_NEED_WAKEUP` checks.
  - `release_ingress_buffers_internal(...)`, `release_ingress_buffers_batch(...)`, `release_ingress_buffer(uint16_t bid)` — Vectorized and scalar provided-buffer recycling helpers.

## 3. References

1. Axboe, Jens. "Efficient IO with io_uring", Oracle, 2019.
