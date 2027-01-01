# SlabFlux I/O: io_uring Egress ([`slabflux/io/uring_egress.hpp`](../../../include/slabflux/io/uring_egress.hpp))

## 1. Architectural Overview
Standard `sendto()` or `write()` syscalls on an outbound network path incur a user-to-kernel context switch per packet, stall under socket backpressure, and require explicit synchronization to reclaim transmitted buffers back to a memory pool. `uring_egress` (in `namespace slabflux::io`) eliminates this overhead as SlabFlux's dedicated, zero-copy, vectorized Linux `io_uring` egress boundary for conduit-driven pipelines.

Decoupled from upstream producers via a lock-free `TargetConduit` (such as an SPSC conduit or MPMC mesh slice), `uring_egress` pops outbound frames, submits batched non-blocking `io_uring_prep_send` requests using `SQPOLL` when available, and reclaims completed frame pointers back to `PoolType` via CQE draining without hot-path memory copies or synchronous `sendto()` syscalls.

## 2. Data Structures, Memory Layout & Alignment
- **Template**: `template <typename TargetConduit, typename PoolType, std::size_t TotalEntries = 512> class alignas(64) uring_egress`
- **Compile-time constraint**: `static_assert((TotalEntries & (TotalEntries - 1)) == 0, "io_uring ring density must be an exact power of 2");`
- **Private constants & members**:
  - `MAX_BURST_SIZE = 32`
  - `int socket_fd_{-1}`
  - `io_uring ring_{}`
  - `TargetConduit& interconnect_conduit_`, `PoolType& mem_pool_`, `std::atomic<bool>& running_sentinel_`
  - `alignas(64) std::size_t inflight_count_{0}` — Cache-line isolated counter of inflight SQEs.
  - `char* cached_pool_base_{nullptr}` — Cached base pointer from `mem_pool_.data()`.

## 3. Algorithms, Concurrency & Invariants
- **Ring Initialization Fallback Chain**:
  1. `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER` (`sq_thread_idle = 2000`)
  2. `IORING_SETUP_SQPOLL` (`sq_thread_idle = 2000`)
  3. `::io_uring_queue_init(TotalEntries, &ring_, 0)` (throws `std::runtime_error("io_uring init failed")` on failure).
- **Vectorized Poll Loop (`poll_egress()`)**:
  - **1. Reclaim Completions**: Drains CQEs in batches of `MAX_BURST_SIZE` (32) via `::io_uring_peek_batch_cqe` until empty. Uses branchless bit-masking:
    - Collects `user_data` for pool release when `(cqes[i]->flags & IORING_CQE_F_NOTIF) == 0` (releasing on the SEND completion, decoupled from `NOTIF`).
    - Decrements `inflight` when `(cqes[i]->flags & IORING_CQE_F_MORE) == 0` (actual SQE lifecycle completion).
    - Advances CQ and releases via `pool.release_batch` (or per-element `pool.release`), then commits `inflight_count_ = inflight`.
  - **2. Dispatch Burst**:
    - If `inflight >= TotalEntries`, checks `IORING_SQ_NEED_WAKEUP` via `::io_uring_smp_load_acquire(ring.sq.kflags)` (when `IORING_SETUP_SQPOLL` is active) and returns.
    - Pops up to `MAX_BURST_SIZE` items from `conduit.pop_batch`. If `count == 0`, performs the same `SQ_NEED_WAKEUP` check (when `inflight > 0`) and returns.
    - Resolves each item's address via `extract_and_decouple` (vaporizing & recycling if `safe_type_id == 0`), `extract_via_subsumption` (releasing original address if null), raw pointer, or `.get_address()`.
    - Optionally validates `user_frame->validate_chrysalis()`, releasing and skipping corrupted frames.
    - Acquires SQE via `uring_shim::get_sqe(&ring)`. On `nullptr`, reverts remaining items via `conduit.revert_batch` or releases them to `pool`, then breaks.
    - Prepares `io_uring_prep_send(sqe, sock, raw->data, raw->payload_length, MSG_DONTWAIT)` with `sqe->user_data = reinterpret_cast<uint64_t>(raw)`.
  - **3. Doorbell Fusion**: Submits once via `uring_shim::submit(&ring)` if `need_submit` is true or if `inflight > 0` and `IORING_SQ_NEED_WAKEUP` is set (observed with `io_uring_smp_load_acquire`).

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    template <typename TargetConduit, typename PoolType, std::size_t TotalEntries = 512>
    class alignas(64) uring_egress {
    public:
        explicit uring_egress(
            int sock,
            TargetConduit& conduit,
            PoolType& pool,
            std::atomic<bool>& running
        );
        ~uring_egress() noexcept;
        uring_egress(const uring_egress&) = delete;
        uring_egress& operator=(const uring_egress&) = delete;

        [[nodiscard]] inline bool is_sqpoll_active() const noexcept;
        SLAB_FORCE_INLINE void poll_egress() noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
