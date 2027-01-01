# Foundation: uring_duplex.hpp

**Header:** [`include/slabflux/io/uring_duplex.hpp`](../../../include/slabflux/io/uring_duplex.hpp)

## 1. Theoretical & Hardware Foundation

`uring_duplex` combines full-duplex socket ingress and egress onto a single `io_uring` instance using two kernel features that eliminate per-packet syscalls and copies on the hot path:

1. **Provided Buffer Rings & Multishot Receive:** A page-aligned `io_uring_buf_ring` backed by `MAP_POPULATE` anonymous memory is registered with the kernel (`BGID_INGRESS = 1`). A single `IORING_OP_RECV` multishot SQE (`IOSQE_BUFFER_SELECT`) stays armed across arrivals, allowing the kernel to select buffers directly from the ring without re-submitting SQEs per packet.
2. **SQPOLL & Doorbell Fusion:** Initializing the ring with `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER` (with fallbacks) lets a kernel polling thread consume SQEs without `io_uring_enter` transitions unless `IORING_SQ_NEED_WAKEUP` is observed via `::io_uring_smp_load_acquire(ring.sq.kflags)`. Draining CQEs before popping outbound work frees SQ slots first and coalesces wakeups to at most one submission kick per `poll_runtime()` cycle.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/uring_duplex.hpp`](../../../include/slabflux/io/uring_duplex.hpp)
- **Namespace:** `slabflux::io`
- **Primary Symbol:** `template <typename InboundConduit, typename OutboundConduit, typename PoolType, std::size_t RingEntries = 256> class alignas(64) uring_duplex`
- **Key Invariants & Implementation Details:**
  - **Ring & Buffer Constants:** `RingEntries` must be a power of 2 (`static_assert`); `BUFFER_STRIDE = 2048`, `BGID_INGRESS = 1`, `MAX_BURST_SIZE = 32`.
  - **Provided Buffer Ring (`setup_provided_buffer_ring`):** Allocates `ibr_` via `::posix_memalign(..., 4096, ...)` and `ingress_buffer_pool_` via `::mmap(..., MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE, ...)`, registers with `::io_uring_register_buf_ring`, and offsets DMA targets by `offsetof(transport::raw_tcp_frame, data)`.
  - **Multishot Ingress (`prime_multishot_receive`):** Prepares multishot recv via `uring_shim::prep_recv_multishot` with `IOSQE_BUFFER_SELECT`, `BGID_INGRESS`, and sentinel `user_data = 0xFFFFFFFFFFFFFFFFULL`.
  - **Hot-Path Loop (`SLAB_FORCE_INLINE void poll_runtime() noexcept`):**
    - Peeks up to 32 CQEs (`uring_shim::peek_batch_cqe`), prefetches the next buffer with `_mm_prefetch(..., _MM_HINT_T0)`, packs inbound `raw_tcp_frame` pointers with `core::tagged_pointer::pack(buffer_id, frame)`, tracks TX completions (`IORING_CQE_F_NOTIF`, `IORING_CQE_F_MORE`), advances CQ (`::io_uring_cq_advance`), and pushes RX batches to `ingress_conduit_`.
    - Re-primes multishot receive if terminated while `running_sentinel_` is active.
    - Pops outbound batches from `egress_conduit_` bounded by `RingEntries - inflight`, prepares `io_uring_prep_send(..., MSG_DONTWAIT)`, and performs doorbell fusion.
  - **Buffer Reclamation:** `release_ingress_buffers_internal`, `release_ingress_buffers_batch`, and `release_ingress_buffer` return consumed buffer IDs to `ibr_` via `uring_shim::buf_ring_add` and `uring_shim::buf_ring_advance`.

## 3. References

1. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Archives. (Multishot and submission queue linkage).
2. **Stevens, W. R.** (2013). *UNIX Network Programming*. (Bidirectional full-duplex socket constraints).
