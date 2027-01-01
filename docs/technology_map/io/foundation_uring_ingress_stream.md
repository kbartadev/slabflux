# Foundation: uring_ingress_stream.hpp

**Header:** [`include/slabflux/io/uring_ingress_stream.hpp`](../../../include/slabflux/io/uring_ingress_stream.hpp)

## 1. Theoretical & Hardware Foundation

`uring_ingress_stream` combines Linux `io_uring` multishot receive, provided buffer rings, and pool-backed DMA mapping to stream incoming packets directly into an application pipeline:

- **SQPOLL Thread Affinity with Graceful Fallback:** The constructor configures `io_uring` with `4096` SQ entries, `8192` CQ entries (`cq_entries`), `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`, and `sq_thread_cpu = kernel_cpu_core` (default `3`), falling back to `IORING_SETUP_SQPOLL` without CPU affinity and then to standard `::io_uring_queue_init` if kernel privileges or flags are unavailable.
- **Pool-Backed Provided Buffer Ring:** A 4096-byte-aligned `io_uring_buf_ring` (`4096` entries, `BGID_INGRESS = 1`) is registered with the kernel. Every slot in `memory_pool` is indexed in `dma_map_` (`get_raw_ptr_by_id(i)` or `get_ptr(i)`) and added to `ibr_` with stride `MaxPayloadSize` (default `2048`).
- **Software Prefetching & Structural Introspection:** During `poll_hot_path()`, CQEs are peeked in batches of `32` (`uring_shim::peek_batch_cqe`). For consecutive CQEs carrying `IORING_CQE_F_BUFFER`, `_mm_prefetch(..., _MM_HINT_T0)` primes L1D for the next event pointer before processing the current one. Payload length is written to `buffer_length`, `payload_length`, or `length` via C++20 `requires` introspection, and optional `validate_resonance()` filtering drops invalid frames before dispatch.
- **Decoupled Dispatch & Doorbell Fusion:** Valid frames are dispatched to `app_pipeline.dispatch(...)` after `::io_uring_cq_advance`, recycled back into `ibr_` in a single `uring_shim::buf_ring_advance`, and submitted at most once per cycle (or when `IORING_SQ_NEED_WAKEUP` is set via `::io_uring_smp_load_acquire(r.sq.kflags)`).

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/uring_ingress_stream.hpp`](../../../include/slabflux/io/uring_ingress_stream.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::io`):**
  - `template <typename PoolType, typename PipelineType, std::size_t MaxPayloadSize = 2048> struct alignas(64) uring_ingress_stream` — Cache-line aligned `io_uring` stream receiver.
  - `EventType` — `std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>`.
  - `BGID_INGRESS = 1` — Provided buffer group identifier.
  - `is_sqpoll_active() const noexcept` — Returns `(ring.flags & IORING_SETUP_SQPOLL) != 0`.
  - `arm_socket(int socket_fd) noexcept` — Arms multishot receive (`uring_shim::prep_recv_multishot`) with `IOSQE_BUFFER_SELECT` and `BGID_INGRESS`.
  - `poll_hot_path() noexcept` (`SLAB_FORCE_INLINE`) — Drains CQE batches of up to 32, prefetches via `_mm_prefetch`, validates optional `validate_resonance()`, dispatches via `app_pipeline.dispatch`, and recycles buffers back to `ibr_`.

## 3. References

1. Axboe, Jens. "Efficient IO with io_uring", Oracle, 2019.
2. Intel Corporation. "Intel® 64 and IA-32 Architectures Optimization Reference Manual" (Cache Prefetching).
3. Cloudflare Engineering. "How to achieve low latency with io_uring", 2020.
