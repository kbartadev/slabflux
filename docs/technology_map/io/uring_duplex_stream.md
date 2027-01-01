# SlabFlux I/O: uring_duplex_stream ([`slabflux/io/uring_duplex_stream.hpp`](../../../include/slabflux/io/uring_duplex_stream.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Routing traffic through intermediate SPSC/MPMC conduits adds queuing latency when an application pipeline can run synchronously on the I/O core, while conventional TCP stream loops incur per-read heap allocations, `recv`/`send` syscall overhead, and kernel buffer copies.
- **What It Is For & Where It Fits:** `uring_duplex_stream` is SlabFlux's direct, synchronous-dispatch bidirectional `io_uring` engine for connection-oriented (TCP) stream workloads. It binds directly to a `PoolType` and `PipelineType`, replenishing its provided buffer ring from `pool.make_raw()` and invoking `pipe.dispatch(...)` inline on completed RX events while submitting outbound writes via `dispatch()` on the same ring. Use it when low-latency TCP stream processing executes directly on the I/O worker thread without intermediate conduits.

## 1. Architectural Overview
`uring_duplex_stream` (in `namespace slabflux::io`) governs bidirectional, connection-oriented (TCP) stream workloads over a single Linux `io_uring` ring. Unlike `uring_duplex` (which bridges SPSC/MPMC conduits and `mmap`-allocated ingress buffers), `uring_duplex_stream` binds directly to a `PoolType` and a synchronous `PipelineType`, dynamically replenishing the provided buffer ring from `pool.make_raw()` and dispatching completed RX events inline to `pipe.dispatch(...)`.

## 2. Data Structures, Memory Layout & Alignment
- **Template**: `template <typename PoolType, typename PipelineType, std::size_t MaxPayload = 2048> struct alignas(64) uring_duplex_stream`
- **Type alias**: `using Event = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>;`
- **Constant**: `static constexpr uint16_t BGID = 1;`
- **Members**:
  - `io_uring ring{}`
  - `PoolType& pool`
  - `PipelineType& pipe`
  - `int fd{-1}`
  - `io_uring_buf_ring* br{nullptr}` — 4096-byte aligned (`posix_memalign`) provided buffer ring.
  - `std::size_t br_mask{0}`
  - `Event** dma_map{nullptr}` — Heap-allocated lookup array mapping 16-bit buffer ID (`bid`) to `Event*`.
  - `bool pending_submit{false}` — Tracks whether `dispatch()` or `prime_recv()` enqueued SQEs since the last submit.
  - `bool rx_active{false}` — Tracks whether the multishot `recv` SQE is currently armed in the kernel.

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Provided Buffer Ring Sizing**:
  - Configures `io_uring` with `4096` SQ entries and `cq_entries = 8192`: tries `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF | IORING_SETUP_SINGLE_ISSUER` (with `sq_thread_cpu = cpu`), falls back to `IORING_SETUP_SQPOLL`, then to `io_uring_queue_init(4096, &ring, 0)`.
  - Computes `b_count` as the largest power of 2 `<= pool.capacity() / 2` (minimum `1`).
  - Allocates `b_count * sizeof(io_uring_buf)` via `posix_memalign`, registers `BGID = 1`, allocates `dma_map = new Event*[b_count]`, populates each slot from `pool.make_raw()` (resolving `ev->raw_buffer`, `ev->data`, or `ev`), primes `prime_recv()`, and submits.
  - Destructor unregisters `BGID`, frees `br`, returns all captive `dma_map[i]` events to `pool.release(...)`, deletes `dma_map`, and calls `io_uring_queue_exit(&ring)`.
- **Outbound Dispatch (`dispatch(Event* ev, std::size_t len)`)**:
  - Acquires an SQE via `uring_shim::get_sqe(&ring)`. If unavailable, immediately calls `pool.release(ev)` and returns `false`.
  - Prepares `io_uring_prep_send(sqe, fd, ptr, len, MSG_DONTWAIT)` with `sqe->user_data = reinterpret_cast<uint64_t>(ev)` and sets `pending_submit = true`.
- **Runtime Poll (`poll_runtime()`)**:
  - Drains CQEs in batches of 32 (`peek_batch_cqe`) until empty.
  - **RX (`ud == 0xFFFFFFFFFFFFFFFFULL`)**: Clears `rx_active` if `(fl & IORING_CQE_F_MORE) == 0`. Prefetches the next CQE's `Event*` (`_mm_prefetch(..., _MM_HINT_T0)`). When `IORING_CQE_F_BUFFER` is set and `res > 0`, allocates a replacement `new_ev = pool.make_raw()`:
    - On success, swaps `dmap[bid] = new_ev`, stages `new_ev` into `br`, sets `ev->payload_length` / `length` / `buffer_length = res`, and appends `ev` to `rx_batch`.
    - On pool exhaustion (`new_ev == nullptr`) or `res <= 0`, drops/recycles `ev` directly back into `br` (backpressure).
  - **TX (`ud != 0xFFFFFFFFFFFFFFFFULL`)**: Appends `Event*` to `tx_rel` and increments `tx_rel_count` only when `(fl & IORING_CQE_F_MORE) == 0` (waiting for the final/notification CQE).
  - Advances CQ, invokes `p.dispatch(rx_batch[i])` for each RX event, batch-releases `rx_batch` back to `pool`, advances `br` by `provided_count`, and batch-releases `tx_rel`.
  - Re-arms `prime_recv()` if `!rx_active`, folds `pending_submit`, and performs doorbell fusion (`uring_shim::submit(&r)` or `IORING_SQ_NEED_WAKEUP` check via `::io_uring_smp_load_acquire(r.sq.kflags)`).

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    template <typename PoolType, typename PipelineType, std::size_t MaxPayload = 2048>
    struct alignas(64) uring_duplex_stream {
        using Event = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>;
        static constexpr uint16_t BGID = 1;

        uring_duplex_stream(PoolType& p, PipelineType& pl, int sock, unsigned cpu = 3);
        ~uring_duplex_stream();

        [[nodiscard]] inline bool is_sqpoll_active() const noexcept;
        SLAB_FORCE_INLINE bool dispatch(Event* ev, std::size_t len) noexcept;
        SLAB_FORCE_INLINE void poll_runtime() noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
