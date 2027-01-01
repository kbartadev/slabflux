# SlabFlux I/O: Baremetal Egress ([`slabflux/io/baremetal_egress.hpp`](../../../include/slabflux/io/baremetal_egress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard blocking `write()` / `send()` syscalls stall the calling thread on kernel socket or file-descriptor transitions and copy user-space payloads into kernel buffers on every transmission.
- **What It Is For & Where It Fits:** `baremetal_egress` (`slabflux::io`) wraps Linux `io_uring` (preferring `IORING_SETUP_SQPOLL` with `IORING_SETUP_SQ_AFF` and falling back gracefully to standard `io_uring`) to submit non-blocking, zero-copy writes directly from caller-supplied pinned memory (`const EventType*`) to a target socket or file descriptor. Downstream egress threads call `send()` to dispatch fixed-size events or packets asynchronously without blocking on completion harvesting.

## 1. Architectural Overview
`slabflux::io::baremetal_egress` provides a zero-copy network/file descriptor egress engine built on Linux `io_uring`.

- **Execution & Concurrency Model:** Designed for a single producer thread submitting fixed-size `EventType` payloads to an `io_uring` submission queue. When permitted by the kernel, it enables `IORING_SETUP_SQPOLL` with CPU affinity (`IORING_SETUP_SQ_AFF`) so a kernel submission-queue polling thread drains SQEs asynchronously without per-send syscalls.
- **Memory Model:** Transmits directly from the caller-supplied `const EventType*` address (intended to reside in pinned slab memory) without intermediate user-space copies.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename EventType, size_t Capacity> class baremetal_egress`
Private members:
- `io_uring ring_` — Underlying `liburing` ring instance.
- `int fd_{-1}` — Target socket or file descriptor passed at construction.
- `bool valid_{false}` — Tracks whether `ring_` was successfully initialized (guards `~baremetal_egress()` and `send()`).

## 3. Algorithms, Concurrency & Invariants
- **Graceful `io_uring` Initialization Fallback:**
  1. Attempts `io_uring_queue_init_params(Capacity, &ring_, &params)` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` and `params.sq_thread_cpu = sq_core_id`.
  2. If that fails (`ret < 0`), retries with `params.flags = IORING_SETUP_SQPOLL` (without CPU affinity).
  3. If that also fails, falls back to `io_uring_queue_init(Capacity, &ring_, 0)` (standard non-SQPOLL ring).
  4. If all three fail, throws `std::system_error(-ret, std::generic_category(), "io_uring_queue_init_params failed")`, preserving the initial `ret` error code.
- **Non-Blocking Submission (`send`):**
  - Guards on `SL_EXPECT_FALSE(!valid_)` and returns immediately if invalid.
  - Acquires an SQE via `uring_shim::get_sqe(&ring_)`.
  - If `sqe` is non-null (`[[likely]]`), prepares an asynchronous write with `io_uring_prep_write(sqe, fd_, ev, sizeof(EventType), 0)` and submits via `uring_shim::submit(&ring_)`.
  - Does not block waiting for a CQE; completion harvesting is deferred/handled asynchronously by SQPOLL.
  - If `get_sqe` returns `nullptr` (ring full), the event is silently dropped without blocking.

## 4. Public API & Signatures
In `namespace slabflux::io`:
```cpp
template<typename EventType, size_t Capacity>
class baremetal_egress {
public:
    baremetal_egress(int socket_fd, int sq_core_id);
    ~baremetal_egress();
    inline void send(const EventType* ev) noexcept;
};
```
- **`baremetal_egress(int socket_fd, int sq_core_id)`**: Initializes the `io_uring` queue with SQPOLL/affinity fallback; throws `std::system_error` if all initialization attempts fail.
- **`~baremetal_egress()`**: Calls `io_uring_queue_exit(&ring_)` if `valid_` is `true`.
- **`send(const EventType* ev) noexcept`**: Non-blocking write submission of `sizeof(EventType)` bytes at offset `0` to `fd_`.

## 5. Internal Dependencies
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/core/pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
