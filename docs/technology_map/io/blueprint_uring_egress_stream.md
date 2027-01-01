# Blueprint: uring_egress_stream.hpp

**Header:** [`include/slabflux/io/uring_egress_stream.hpp`](../../../include/slabflux/io/uring_egress_stream.hpp)

## 1. Architectural Role
Asynchronous `io_uring` stream egress engine in `slabflux::io`. Enqueues individual outbound `send` operations (`io_uring_prep_send` with `MSG_DONTWAIT`) onto an `SQPOLL`-enabled ring, decouples doorbell flushing, and reclaims completed `EventType*` buffers in batches back to `PoolType`.

## 2. Core Components & API Quick-Reference
- **`template <typename PoolType> struct alignas(64) uring_egress_stream`**
  - **Type Alias:** `using EventType = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>;`
  - **Constructor:** `uring_egress_stream(PoolType& p, int sock_fd, unsigned kernel_cpu_core = 3)`
    - Initializes a 4096-entry SQ / 8192-entry CQ `io_uring` (`IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `kernel_cpu_core`, falling back to `IORING_SETUP_SQPOLL` then `io_uring_queue_init`).
  - **Destructor:** Calls `::io_uring_queue_exit(&ring)`.
  - **`[[nodiscard]] inline bool is_sqpoll_active() const noexcept`** — Checks `IORING_SETUP_SQPOLL` in `ring.flags`.
  - **`SLAB_FORCE_INLINE bool dispatch(EventType* req, std::size_t len) noexcept`**
    - Acquires an SQE, resolves the payload pointer (`req->raw_buffer`, `req->data`, or `req`), prepares `io_uring_prep_send(sqe, socket_fd_, buf_ptr, len, MSG_DONTWAIT)` with `user_data = req`, and atomically increments `inflight_` (`std::memory_order_relaxed`). If no SQE is available, releases `req` to `memory_pool` and returns `false`.
  - **`SLAB_FORCE_INLINE void flush_doorbell() noexcept`** — Calls `uring_shim::submit(&ring)`.
  - **`SLAB_FORCE_INLINE void poll_completions() noexcept`**
    - Drains CQEs in batches of 32 (`uring_shim::peek_batch_cqe`), collects `EventType*` pointers where `!(cqe->flags & IORING_CQE_F_NOTIF)`, releases them via `release_batch` or `release`, decrements `inflight_` by the count of final CQEs (`!(cqe->flags & IORING_CQE_F_MORE)`), and wakes SQPOLL if `IORING_SQ_NEED_WAKEUP` is set.

## 3. Integration & Constraints
- **Alignment:** Struct and `std::atomic<std::size_t> inflight_` are `alignas(64)`.
- **Doorbell Control:** `dispatch()` does not submit the ring; callers must invoke `flush_doorbell()` after queueing a batch.
- **Dependencies:** [`include/slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp).
