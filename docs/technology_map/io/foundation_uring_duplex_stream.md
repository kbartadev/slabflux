# Foundation: uring_duplex_stream.hpp

**Header:** [`include/slabflux/io/uring_duplex_stream.hpp`](../../../include/slabflux/io/uring_duplex_stream.hpp)

## 1. Theoretical & Hardware Foundation

`uring_duplex_stream` implements a stream-oriented full-duplex `io_uring` engine backed by a single user-space `PoolType` rather than separate ingress/egress conduits. On initialization, half of `pool.capacity()` (rounded down to a power of two) is pre-allocated and registered in an `io_uring_buf_ring` (`BGID = 1`), and a multishot receive (`IOSQE_BUFFER_SELECT`) is armed.

When a CQE delivers an inbound payload, the engine performs **dynamic buffer replenishment**: it pops a fresh `Event*` from `pool` to immediately restock the consumed buffer ID in the kernel provided-buffer ring, while dispatching the filled `Event*` synchronously into `pipe.dispatch(...)` and releasing it afterward. If the pool is exhausted, the received buffer is recycled directly back to the ring as backpressure. Outbound sends submitted via `dispatch()` are tracked via `IORING_CQE_F_MORE` and released in batch on completion, with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF | IORING_SETUP_SINGLE_ISSUER` and `IORING_SQ_NEED_WAKEUP` doorbell fusion minimizing kernel transitions.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/uring_duplex_stream.hpp`](../../../include/slabflux/io/uring_duplex_stream.hpp)
- **Namespace:** `slabflux::io`
- **Primary Symbol:** `template <typename PoolType, typename PipelineType, std::size_t MaxPayload = 2048> struct alignas(64) uring_duplex_stream`
- **Key Invariants & Implementation Details:**
  - **Ring Setup:** Initializes `io_uring` with 4096 SQ entries and `cq_entries = 8192`, attempting `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF | IORING_SETUP_SINGLE_ISSUER` (`sq_thread_cpu = cpu`) with fallbacks.
  - **Provided Buffer Ring:** Allocates page-aligned `br` (`posix_memalign(..., 4096, ...)`), registers `BGID = 1` via `io_uring_register_buf_ring`, and tracks buffer-ID-to-event ownership in `Event** dma_map`.
  - **Egress (`SLAB_FORCE_INLINE bool dispatch(Event* ev, std::size_t len) noexcept`):** Prepares `io_uring_prep_send(sqe, fd, ptr, len, MSG_DONTWAIT)` with `user_data = reinterpret_cast<uint64_t>(ev)` and sets `pending_submit = true`; releases `ev` immediately if `get_sqe` fails.
  - **Hot-Path Loop (`SLAB_FORCE_INLINE void poll_runtime() noexcept`):**
    - Drains CQEs in batches of 32 (`uring_shim::peek_batch_cqe`), prefetches the next `dma_map` entry via `_mm_prefetch(..., _MM_HINT_T0)`, tracks `rx_active` via `(fl & IORING_CQE_F_MORE) == 0`, and collects TX completions where `(fl & IORING_CQE_F_MORE) == 0`.
    - Dispatches `rx_batch` to `pipe.dispatch(...)`, releases RX and TX batches to `pool`, advances the provided buffer ring (`uring_shim::buf_ring_advance`), re-arms `prime_recv()` if `!rx_active`, and submits if `pending_submit` or `::io_uring_smp_load_acquire(r.sq.kflags) & IORING_SQ_NEED_WAKEUP`.

## 3. References

1. Axboe, Jens. "Efficient IO with io_uring", Oracle, 2019.
2. Stevens, W. Richard. "UNIX Network Programming, Volume 1: The Sockets Networking API", Addison-Wesley.
