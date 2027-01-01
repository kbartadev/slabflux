# SlabFlux I/O: io_uring Egress Stream ([`slabflux/io/uring_egress_stream.hpp`](../../../include/slabflux/io/uring_egress_stream.hpp))

## 1. Architectural Overview
Routing outbound stream writes through an intermediate conduit adds queuing overhead when the caller already holds a `PoolType` event pointer and can submit directly to the ring, whereas synchronous `send()` calls block or pay per-call syscall penalties. `uring_egress_stream` (in `namespace slabflux::io`) solves this as SlabFlux's direct, stream-oriented `io_uring` transmission engine bound directly to a `PoolType` and a socket file descriptor.

When an upstream stream producer submits outbound writes without an intermediate conduit, it calls `dispatch(EventType*, len)` to enqueue `io_uring_prep_send` operations with `MSG_DONTWAIT` directly onto the SQ, while `flush_doorbell()` and `poll_completions()` amortize kernel wakeups and batch-reclaim completed `EventType*` buffers back to `memory_pool`.

## 2. Data Structures, Memory Layout & Alignment
- **Template**: `template <typename PoolType> struct alignas(64) uring_egress_stream`
- **Type alias**: `using EventType = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>;`
- **Members**:
  - `io_uring ring{}`
  - `PoolType& memory_pool`
  - `int socket_fd_{-1}`
  - `alignas(64) std::atomic<std::size_t> inflight_{0}` — Cache-line isolated atomic counter of inflight SQEs.

## 3. Algorithms, Concurrency & Invariants
- **Initialization**: Configures a 4096-entry SQ / 8192-entry CQ `io_uring` instance with fallback chain:
  1. `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (`sq_thread_cpu = kernel_cpu_core`)
  2. `IORING_SETUP_SQPOLL`
  3. `::io_uring_queue_init(4096, &ring, 0)` (throws `std::runtime_error("io_uring init failed")` on failure).
- **Dispatch (`dispatch(EventType* req, std::size_t len)`)**:
  - Acquires an SQE via `uring_shim::get_sqe(&ring)`.
  - If an SQE is available (`SL_EXPECT_TRUE(sqe)`), resolves the payload pointer (`req->raw_buffer`, `req->data`, or `req`), prepares `io_uring_prep_send(sqe, socket_fd_, buf_ptr, len, MSG_DONTWAIT)`, sets `sqe->user_data = reinterpret_cast<uint64_t>(req)`, increments `inflight_.fetch_add(1, std::memory_order_relaxed)`, and returns `true`.
  - If the SQ is full (`sqe == nullptr`), immediately returns `req` via `memory_pool.release(req)` to prevent pool exhaustion and returns `false`.
- **Doorbell & Completion Harvesting**:
  - `flush_doorbell()` invokes `uring_shim::submit(&ring)` to kick the ring.
  - `poll_completions()` drains CQEs in batches of 32 (`uring_shim::peek_batch_cqe`) until empty. For each CQE, records `user_data` for release when `(cqe->flags & IORING_CQE_F_NOTIF) == 0` and counts `finished_sqes` when `(cqe->flags & IORING_CQE_F_MORE) == 0`. Advances the CQ, batch-releases `release_batch` to `memory_pool`, and decrements `inflight_.fetch_sub(finished_sqes, std::memory_order_relaxed)`.
  - Ends with a doorbell pulse check: if `IORING_SETUP_SQPOLL` is active and `::io_uring_smp_load_acquire(r.sq.kflags) & IORING_SQ_NEED_WAKEUP` is set, calls `uring_shim::submit(&r)`.

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    template <typename PoolType>
    struct alignas(64) uring_egress_stream {
        using EventType = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>;

        uring_egress_stream(PoolType& p, int sock_fd, unsigned kernel_cpu_core = 3);
        ~uring_egress_stream() noexcept;

        [[nodiscard]] inline bool is_sqpoll_active() const noexcept;
        SLAB_FORCE_INLINE bool dispatch(EventType* req, std::size_t len) noexcept;
        SLAB_FORCE_INLINE void flush_doorbell() noexcept;
        SLAB_FORCE_INLINE void poll_completions() noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
