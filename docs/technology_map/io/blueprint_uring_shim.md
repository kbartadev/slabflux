# Blueprint: uring_shim.hpp

**Header:** [`include/slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)

## 1. Architectural Role
`slabflux::io::uring_shim` is a thin, header-only C++ `inline` wrapper namespace around `<liburing.h>`. It centralizes `io_uring` lifecycle, submission/completion, zero-copy send, and Provided Buffer Ring calls for I/O components such as `uring_ingress`, `uring_ingress_stream`, and `baremetal_egress`.

## 2. Core Components & API Quick-Reference
All functions live in `namespace slabflux::io::uring_shim`:

- **Ring Lifecycle:**
  - `inline void ring_init(unsigned entries, io_uring* ring, uint32_t flags, uint32_t sq_idle)` — Initializes `io_uring_params` with `flags` and `sq_thread_idle`, calling `::io_uring_queue_init_params`; throws `std::runtime_error` on negative return.
  - `inline void ring_exit(io_uring* ring) noexcept` — Wraps `::io_uring_queue_exit`.
  - `inline void unregister_buffer_ring(io_uring* ring, int bgid) noexcept` — Wraps `::io_uring_unregister_buf_ring`.
- **SQE / CQE & Submission:**
  - `inline io_uring_sqe* get_sqe(io_uring* ring) noexcept` — Wraps `::io_uring_get_sqe`.
  - `inline int submit(io_uring* ring) noexcept` — Wraps `::io_uring_submit`.
  - `inline unsigned peek_batch_cqe(io_uring* ring, io_uring_cqe** cqes, unsigned count) noexcept` — Wraps `::io_uring_peek_batch_cqe`.
- **Network Preparation:**
  - `inline void prep_recv_multishot(io_uring_sqe* sqe, int fd, void* buf, size_t len, int flags) noexcept` — Wraps `::io_uring_prep_recv_multishot`.
  - `inline void prep_send_zc(io_uring_sqe* sqe, int fd, const void* buf, size_t len, int flags, unsigned zc_flags) noexcept` — Wraps `::io_uring_prep_send_zc` (requires Linux 6.0+).
- **Provided Buffer Ring Helpers:**
  - `inline void buf_ring_add(io_uring_buf_ring* br, void* addr, unsigned int len, uint16_t bid, int mask, int buf_offset) noexcept` — Wraps `::io_uring_buf_ring_add`.
  - `inline void buf_ring_advance(io_uring_buf_ring* br, int count) noexcept` — Wraps `::io_uring_buf_ring_advance`.

## 3. Integration & Constraints
- **Error Handling:** Only `ring_init` throws (`std::runtime_error`); all hot-path wrappers are `noexcept`.
- **Kernel Requirements:** `prep_send_zc` requires Linux 6.0+ and corresponding `liburing` support; `prep_recv_multishot` and `buf_ring_*` require `liburing` Provided Buffer Ring support.
- **Header:** [`include/slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- **Dependencies:** `<liburing.h>`, `<stdexcept>`, `<cstdint>`
