# Blueprint: uring_egress.hpp

**Header:** [`include/slabflux/io/uring_egress.hpp`](../../../include/slabflux/io/uring_egress.hpp)

## 1. Architectural Role
Zero-copy Linux `io_uring` vectorized egress boundary in `slabflux::io`. Drains outbound frame tokens from a `TargetConduit`, optionally validates integrity envelopes, submits `io_uring_prep_send` operations over `SQPOLL`, and recycles completed frames back to `PoolType`.

## 2. Core Components & API Quick-Reference
- **`template <typename TargetConduit, typename PoolType, std::size_t TotalEntries = 512> class alignas(64) uring_egress`**
  - **Compile-Time Guard:** `TotalEntries` must be a power of 2.
  - **Constant:** `static constexpr std::size_t MAX_BURST_SIZE = 32;`
  - **Constructor:** `explicit uring_egress(int sock, TargetConduit& conduit, PoolType& pool, std::atomic<bool>& running)`
    - Initializes `io_uring` with fallback chain: `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER` (`sq_thread_idle = 2000`) -> `IORING_SETUP_SQPOLL` -> `::io_uring_queue_init`.
  - **`[[nodiscard]] inline bool is_sqpoll_active() const noexcept`** — Checks `IORING_SETUP_SQPOLL` in `ring_.flags`.
  - **`SLAB_FORCE_INLINE void poll_egress() noexcept`**
    1. **Reclaim Completions:** Peeks CQEs in batches of 32 (`::io_uring_peek_batch_cqe`), releasing `user_data` pointers to `mem_pool_` when `!(flags & IORING_CQE_F_NOTIF)` and decrementing `inflight_count_` when `!(flags & IORING_CQE_F_MORE)`.
    2. **Dispatch Burst:** When `inflight_count_ < TotalEntries`, pops up to 32 items from `interconnect_conduit_.pop_batch`. Resolves addresses via `extract_and_decouple`, `extract_via_subsumption`, raw pointer, or `.get_address()` (vaporizing/releasing invalid entries), and optionally checks `validate_chrysalis()`. Submits `io_uring_prep_send(sqe, sock, raw->data, raw->payload_length, MSG_DONTWAIT)`; reverts or releases remaining items if `get_sqe` returns `nullptr`.
    3. **Doorbell Fusion:** Calls `uring_shim::submit(&ring)` when new SQEs were queued or `IORING_SQ_NEED_WAKEUP` is set.

## 3. Integration & Constraints
- **Payload Format:** Casts resolved addresses to `transport::raw_tcp_frame*` and transmits `raw->data` of length `raw->payload_length` with `MSG_DONTWAIT`.
- **Threading & Alignment:** Non-copyable, `alignas(64)`; `poll_egress()` must be pinned to a single outbound worker thread (`IORING_SETUP_SINGLE_ISSUER`).
- **Dependencies:** [`include/slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp), [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp).
