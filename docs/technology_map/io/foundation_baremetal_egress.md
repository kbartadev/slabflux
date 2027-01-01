# Foundation: baremetal_egress.hpp

**Header:** [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)

## 1. Theoretical & Hardware Foundation
`baremetal_egress` implements low-latency asynchronous egress using Linux `io_uring` in Submission Queue Polling (`SQPOLL`) mode:

- **Kernel-Side SQPOLL & Core Affinity**: By initializing the ring with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`, a dedicated kernel thread pinned to `sq_core_id` continuously polls the shared Submission Queue (SQ) ring. Application threads submit I/O descriptors into shared memory without issuing `io_uring_enter` syscalls on every write.
- **Graceful Initialization Fallback**: Because `IORING_SETUP_SQPOLL` and `IORING_SETUP_SQ_AFF` require elevated privileges (`CAP_SYS_NICE` / `CAP_SYS_ADMIN` on older kernels), the constructor falls back to `IORING_SETUP_SQPOLL` without CPU affinity, and then to standard `io_uring_queue_init(Capacity, &ring_, 0)` if `SQPOLL` is unavailable.
- **Fire-and-Forget Submission**: `send()` acquires a Submission Queue Entry (SQE), prepares an asynchronous write of `sizeof(EventType)` bytes directly from the caller's pinned `EventType*` buffer, and submits it without blocking for a Completion Queue Entry (CQE).

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp)
- **Namespace**: `slabflux::io`
- **Verified Symbols & Invariants**:
  - `template<typename EventType, size_t Capacity> class baremetal_egress`:
    - Holds `io_uring ring_`, `int fd_`, and `bool valid_`.
    - `baremetal_egress(int socket_fd, int sq_core_id)`: Attempts `io_uring_queue_init_params` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (`sq_thread_cpu = sq_core_id`), falling back to `IORING_SETUP_SQPOLL` and then `io_uring_queue_init`; throws `std::system_error` if all fail.
    - `~baremetal_egress()`: Calls `io_uring_queue_exit(&ring_)` when `valid_` is true.
    - `send(const EventType* ev) noexcept`: Acquires an SQE via `uring_shim::get_sqe(&ring_)`, prepares the write with `io_uring_prep_write(sqe, fd_, ev, sizeof(EventType), 0)`, and submits via `uring_shim::submit(&ring_)`.

## 3. References
1. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Documentation.
2. **Corbet, J.** *io_uring* and `IORING_SETUP_SQPOLL` kernel interface documentation.
