# Blueprint: uring_duplex.hpp

**Header:** [`include/slabflux/io/uring_duplex.hpp`](../../../include/slabflux/io/uring_duplex.hpp)

## 1. Architectural Role
Zero-copy Linux `io_uring` bidirectional network engine in `slabflux::io`. Combines multishot `recv` over a kernel-registered Provided Buffer Ring (`BGID_INGRESS`) with batched non-blocking `send` operations on a single `io_uring` instance, bridging between NIC sockets and `InboundConduit`/`OutboundConduit`.

## 2. Core Components & API Quick-Reference
- **`template <typename InboundConduit, typename OutboundConduit, typename PoolType, std::size_t RingEntries = 256> class alignas(64) uring_duplex`**
  - **Compile-Time Guard:** `RingEntries` must be a power of 2.
  - **Constants:** `BUFFER_STRIDE = 2048`, `BGID_INGRESS = 1` (public); `MAX_BURST_SIZE = 32` (private).
  - **Constructor:** `explicit uring_duplex(int sock, InboundConduit& in_conduit, OutboundConduit& out_conduit, PoolType& pool, std::atomic<bool>& running)`
    - Initializes `io_uring` with fallback chain: `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER` (idle 2000 ms) -> `IORING_SETUP_SQPOLL` (idle 2000 ms) -> `::io_uring_queue_init`.
    - Allocates 4096-byte-aligned `io_uring_buf_ring` (`ibr_`), `mmap`s `RingEntries * BUFFER_STRIDE` bytes (`MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE`), registers the buffer ring offsetting each slot by `offsetof(transport::raw_tcp_frame, data)`, and calls `prime_multishot_receive()`.
  - **`[[nodiscard]] inline bool is_sqpoll_active() const noexcept`** — Checks `IORING_SETUP_SQPOLL` in `ring_.flags`.
  - **`void prime_multishot_receive() noexcept`** — Submits `uring_shim::prep_recv_multishot` with `IOSQE_BUFFER_SELECT`, `BGID_INGRESS`, and `user_data = 0xFFFFFFFFFFFFFFFFULL`.
  - **`SLAB_FORCE_INLINE void poll_runtime() noexcept`**
    1. Drains CQEs in batches of up to 32, prefetching the next buffer (`_mm_prefetch`). Dispatches RX frames (`user_data == 0xFFFFFFFFFFFFFFFFULL`) as `core::tagged_pointer` tokens (with optional `embed_symmetry` / `anchor_to_lightcone`) into `ingress_conduit_.push_batch` (returning overflow via `release_ingress_buffers_internal`). Releases TX pool buffers when `!(flags & IORING_CQE_F_NOTIF)` and decrements `tx_inflight_` when `!(flags & IORING_CQE_F_MORE)`.
    2. Re-primes multishot receive if terminated while `running_sentinel_` is `true`.
    3. Pops up to `min(RingEntries - tx_inflight_, 32)` outbound frames from `egress_conduit_` and submits `io_uring_prep_send(..., MSG_DONTWAIT)` (reverting or releasing on `get_sqe == nullptr`).
    4. Executes amortized doorbell submission (`uring_shim::submit`) if needed or if `IORING_SQ_NEED_WAKEUP` is set.
  - **`release_ingress_buffers_internal` / `release_ingress_buffers_batch` / `release_ingress_buffer`** — Returns processed RX buffer IDs back to `ibr_`.

## 3. Integration & Constraints
- **Threading:** Non-copyable; `poll_runtime()` must be pinned to a single isolated I/O worker thread (`IORING_SETUP_SINGLE_ISSUER`).
- **Alignment:** Class, `tx_inflight_`, and `rx_total_ingressed_` are `alignas(64)`.
- **Dependencies:** [`include/slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp), [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp).
