# Foundation: uring_shim.hpp

**Header:** [`include/slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)

## 1. Theoretical & Hardware Foundation

`uring_shim` provides a zero-overhead inline abstraction layer over `liburing.h` so SlabFlux `io_uring` ingress and egress components share a uniform, non-virtual interface to Linux kernel ring operations:

- **Inline Forwarding:** Every helper in `slabflux::io::uring_shim` is declared `inline` (and `noexcept` for hot-path ring operations), allowing the compiler to inline `liburing` calls directly into `poll_ingress()` / `poll_hot_path()` loops without call overhead.
- **Ring Lifecycle & Submission/Completion Primitives:** Wraps `::io_uring_queue_init_params` (throwing `std::runtime_error` on negative return), `::io_uring_queue_exit`, `::io_uring_get_sqe`, `::io_uring_submit`, and `::io_uring_peek_batch_cqe`.
- **Multishot Receive, Zero-Copy Send, and Provided Buffer Rings:** Exposes `::io_uring_prep_recv_multishot`, `::io_uring_prep_send_zc` (Linux 6.0+ zero-copy send), `::io_uring_unregister_buf_ring`, `::io_uring_buf_ring_add`, and `::io_uring_buf_ring_advance` for kernel-managed buffer ring recycling.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- **Verified Symbols (`namespace slabflux::io::uring_shim`):**
  - `ring_init(unsigned entries, io_uring* ring, uint32_t flags, uint32_t sq_idle)` — Initializes `io_uring_params` with `flags` and `sq_thread_idle`, throwing `std::runtime_error` on failure.
  - `ring_exit(io_uring* ring) noexcept` — Tears down the ring via `::io_uring_queue_exit`.
  - `unregister_buffer_ring(io_uring* ring, int bgid) noexcept` — Unregisters a provided buffer ring.
  - `get_sqe(io_uring* ring) noexcept` — Acquires the next available `io_uring_sqe*`.
  - `prep_recv_multishot(io_uring_sqe* sqe, int fd, void* buf, size_t len, int flags) noexcept` — Prepares a multishot receive SQE.
  - `submit(io_uring* ring) noexcept` — Submits pending SQEs via `::io_uring_submit`.
  - `peek_batch_cqe(io_uring* ring, io_uring_cqe** cqes, unsigned count) noexcept` — Peeks up to `count` CQEs without blocking.
  - `prep_send_zc(io_uring_sqe* sqe, int fd, const void* buf, size_t len, int flags, unsigned zc_flags) noexcept` — Prepares a zero-copy send SQE.
  - `buf_ring_add(...) noexcept` & `buf_ring_advance(...) noexcept` — Adds buffers to and advances the tail of an `io_uring_buf_ring`.

## 3. References

1. Axboe, Jens. "liburing documentation", Linux Kernel Organization.
