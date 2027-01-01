# Blueprint: baremetal_egress.hpp

**Header:** [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)

## 1. Architectural Role

`baremetal_egress` implements low-latency asynchronous socket egress backed by Linux `io_uring` (`liburing` via `uring_shim.hpp`). By configuring kernel submission-queue polling (`IORING_SETUP_SQPOLL` with optional core affinity `IORING_SETUP_SQ_AFF`), it allows the hot path to submit writes from pinned event buffers without blocking on completion events.

## 2. Core Components & API Quick-Reference

### `template<typename EventType, size_t Capacity> class baremetal_egress` (`slabflux::io`)
- **Constructor**: `baremetal_egress(int socket_fd, int sq_core_id)`
  - Initializes `io_uring` with queue depth `Capacity`.
  - Attempts `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `sq_core_id`; falls back to `IORING_SETUP_SQPOLL`, then flags `0`, throwing `std::system_error` if initialization fails.
- **Destructor**: `~baremetal_egress()`
  - Calls `io_uring_queue_exit(&ring_)` when `valid_` is true.
- **Transmission**: `inline void send(const EventType* ev) noexcept`
  - Returns immediately if `!valid_`.
  - Obtains an SQE via `uring_shim::get_sqe(&ring_)`, prepares a write of `sizeof(EventType)` bytes to `fd_` at offset `0` (`io_uring_prep_write`), and submits via `uring_shim::submit(&ring_)`.

## 3. Integration & Constraints

- **Privilege / Kernel Fallback**: `IORING_SETUP_SQPOLL` and `IORING_SETUP_SQ_AFF` may require elevated privileges (`CAP_SYS_NICE` / `CAP_SYS_ADMIN`) depending on kernel version; the constructor silently falls back to standard `io_uring_queue_init` if SQPOLL setup fails.
- **Buffer Residency**: `send(ev)` does not wait for completion; the caller must ensure `*ev` remains valid and unmodified until the kernel finishes reading it (typically backed by a pinned SPSC pool).
- **SQE Exhaustion**: If `uring_shim::get_sqe(&ring_)` returns `nullptr`, `send()` drops the submission silently.
- **Header**: [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
- **Sibling Docs**: [foundation_baremetal_egress.md](foundation_baremetal_egress.md), [baremetal_egress.md](baremetal_egress.md), [uring_shim.md](uring_shim.md)
