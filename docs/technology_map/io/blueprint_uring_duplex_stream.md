# Blueprint: uring_duplex_stream.hpp

**Header:** [`include/slabflux/io/uring_duplex_stream.hpp`](../../../include/slabflux/io/uring_duplex_stream.hpp)

## 1. Architectural Role
Bidirectional `io_uring` stream engine in `slabflux::io` for connection-oriented sockets. Pairs multishot `recv` over a dynamically replenished Provided Buffer Ring (`BGID = 1`) with non-blocking `send` dispatch and synchronous pipeline invocation (`PipelineType::dispatch`).

## 2. Core Components & API Quick-Reference
- **`template <typename PoolType, typename PipelineType, std::size_t MaxPayload = 2048> struct alignas(64) uring_duplex_stream`**
  - **Type Alias:** `using Event = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>;`
  - **Constant:** `static constexpr uint16_t BGID = 1;`
  - **Constructor:** `uring_duplex_stream(PoolType& p, PipelineType& pl, int sock, unsigned cpu = 3)`
    - Initializes a 4096-entry SQ / 8192-entry CQ `io_uring` (`IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF | IORING_SETUP_SINGLE_ISSUER` on `cpu`, falling back to `IORING_SETUP_SQPOLL` then `io_uring_queue_init`).
    - Allocates a Provided Buffer Ring sized to `pool.capacity() / 2` rounded down to a power of 2 (min 1), populates `dma_map` from `pool.make_raw()`, primes multishot `recv`, and submits.
  - **Destructor:** Unregisters and frees `br`, returns captive `dma_map` buffers to `pool.release()`, and calls `io_uring_queue_exit`.
  - **`[[nodiscard]] inline bool is_sqpoll_active() const noexcept`** — Checks `IORING_SETUP_SQPOLL`.
  - **`SLAB_FORCE_INLINE bool dispatch(Event* ev, std::size_t len) noexcept`**
    - Acquires an SQE and prepares `io_uring_prep_send(sqe, fd, ptr, len, MSG_DONTWAIT)` (using `ev->raw_buffer`, `ev->data`, or `ev`), setting `pending_submit = true`. Releases `ev` and returns `false` if no SQE is available.
  - **`SLAB_FORCE_INLINE void poll_runtime() noexcept`**
    - Drains CQEs in batches of 32. For RX (`user_data == 0xFFFFFFFFFFFFFFFFULL`), tracks `IORING_CQE_F_MORE` (`rx_active`), prefetches the next `dma_map` slot, replenishes `br` with `pool.make_raw()` (or recycles `ev` on pool exhaustion/error), and populates `payload_length`/`length`/`buffer_length` if present.
    - Invokes `pipe.dispatch(rx_batch[i])` for each received event, then releases RX and TX (`!(fl & IORING_CQE_F_MORE)`) buffers to `pool`, advances `br`, re-arms multishot `recv` if `!rx_active`, and performs doorbell fusion (`uring_shim::submit`).

## 3. Integration & Constraints
- **Pool Sizing:** `PoolType::capacity()` must be large enough to supply the Provided Buffer Ring (`capacity / 2` rounded down to power-of-2) plus in-flight TX/RX headroom.
- **Ownership:** `poll_runtime()` immediately releases RX events after `pipe.dispatch(rx_batch[i])` returns; `PipelineType::dispatch` must process synchronously or copy out.
- **Dependencies:** [`include/slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp).
