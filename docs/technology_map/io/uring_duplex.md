# SlabFlux I/O: io_uring Duplex ([`slabflux/io/uring_duplex.hpp`](../../../include/slabflux/io/uring_duplex.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Splitting RX and TX across separate `io_uring` instances or relying on POSIX `recv()`/`send()` syscalls doubles kernel-transition overhead, fragments CPU cache locality, and incurs per-packet syscall latency and kernel-to-user buffer copies.
- **What It Is For & Where It Fits:** `uring_duplex` is SlabFlux's unified bidirectional `io_uring` I/O engine for conduit-decoupled pipelines. It shares a single Submission/Completion Queue pair, optional `SQPOLL` thread, and `mmap`-backed provided buffer ring across multishot `recv` and outbound `send` bursts, bridging `InboundConduit` (downstream consumer) and `OutboundConduit` (upstream producer) with `PoolType` buffer reclamation on a single pinned worker core. Use it when bidirectional socket traffic is decoupled from application threads via lock-free conduits.

## 1. Architectural Overview
`uring_duplex` (in `namespace slabflux::io`) unifies ingress and egress networking paths into a single multiplexed Linux `io_uring` instance. By sharing one Submission Queue (SQ) and Completion Queue (CQ) across both multishot receives and outbound sends, a single pinned worker thread (and optional kernel `SQPOLL` thread) drives bidirectional traffic with zero hot-path syscalls and zero-copy buffer management.

## 2. Data Structures, Memory Layout & Alignment
- **Template**: `template <typename InboundConduit, typename OutboundConduit, typename PoolType, std::size_t RingEntries = 256> class alignas(64) uring_duplex`
- **Compile-time constraint**: `static_assert((RingEntries & (RingEntries - 1)) == 0, "io_uring ring density must be an exact power of 2");`
- **Public constants**:
  - `BUFFER_STRIDE = 2048` (bytes per ingress buffer slot)
  - `BGID_INGRESS = 1` (Provided Buffer Group ID)
- **Private constants & members**:
  - `MAX_BURST_SIZE = 32`
  - `int socket_fd_{-1}`
  - `io_uring ring_{}`
  - `InboundConduit& ingress_conduit_`, `OutboundConduit& egress_conduit_`, `PoolType& mem_pool_`, `std::atomic<bool>& running_sentinel_`
  - `io_uring_buf_ring* ibr_{nullptr}` — Page-aligned (`posix_memalign(..., 4096, RingEntries * sizeof(io_uring_buf))`) provided buffer ring descriptor table.
  - `char* ingress_buffer_pool_{nullptr}` — Anonymous `mmap` (`PROT_READ | PROT_WRITE`, `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE`) of `RingEntries * BUFFER_STRIDE` bytes. Each slot `i` points DMA past `offsetof(transport::raw_tcp_frame, data)`.
  - `std::size_t br_mask_{0}`
  - `alignas(64) std::size_t tx_inflight_{0}` — Cache-line isolated inflight TX SQE counter.
  - `alignas(64) uint64_t rx_total_ingressed_{0}` — Cache-line isolated total RX frame counter.

## 3. Algorithms, Concurrency & Invariants
- **Ring Initialization Fallback Chain** (in constructor):
  1. `uring_shim::ring_init(RingEntries, &ring_, IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER, 2000)`
  2. Fallback to `IORING_SETUP_SQPOLL` (idle 2000 ms)
  3. Fallback to `::io_uring_queue_init(RingEntries, &ring_, 0)` (throws `std::runtime_error` on failure)
  4. Registers the provided buffer ring via `setup_provided_buffer_ring()` and arms `prime_multishot_receive()` (`user_data = 0xFFFFFFFFFFFFFFFFULL`, `IOSQE_BUFFER_SELECT`, `buf_group = BGID_INGRESS`).
- **Execution Model (`poll_runtime()`)**:
  - Must be pinned to a single worker core (`SINGLE_ISSUER`). Hoists all member references into local variables/registers.
  - **Phase 1 — Drain CQEs First**: Loops with `uring_shim::peek_batch_cqe(&ring, cqes, MAX_BURST_SIZE)` until empty, freeing SQ slots before TX submission. Prefetches the next CQE's ingress buffer (`_mm_prefetch(..., _MM_HINT_T0)`) using `buffer_id << 11`.
    - **Inbound (`user_data == 0xFFFFFFFFFFFFFFFFULL`)**: On `res > 0` with `IORING_CQE_F_BUFFER`, populates `raw_tcp_frame::payload_length` and `connection_id`, packs `(buffer_id, frame)` into `core::tagged_pointer`, optionally calls `embed_symmetry` or `anchor_to_lightcone`, and appends to `rx_token_batch`. On `res <= 0 && res != -EAGAIN`, marks `multishot_terminated = true` and stores `false` to `running_sentinel_` (`std::memory_order_relaxed`).
    - **Outbound (`user_data != 0xFFFFFFFFFFFFFFFFULL`)**: Collects `user_data` for pool release when `(flags & IORING_CQE_F_NOTIF) == 0`, and decrements `inflight` when `(flags & IORING_CQE_F_MORE) == 0`.
    - Advances CQ (`::io_uring_cq_advance`), batch-releases TX buffers (`pool.release_batch` or per-item `pool.release`), and batch-pushes RX tokens to `in_conduit.push_batch`. Any unpushed RX tokens are immediately recycled via `release_ingress_buffers_internal`.
    - If `multishot_terminated && running.load(std::memory_order_relaxed)`, re-arms `prime_multishot_receive()`.
  - **Phase 2 — Outbound Egress Burst**: Computes `desired_burst = std::min(RingEntries - inflight, MAX_BURST_SIZE)`. Pops from `out_conduit.pop_batch`, resolves `raw_tcp_frame*`, and prepares `io_uring_prep_send(sqe, sock, data_ptr, data_len, MSG_DONTWAIT)` with `sqe->user_data = reinterpret_cast<uint64_t>(addr)`. On `get_sqe` failure, reverts remaining items via `out_conduit.revert_batch` or releases them back to `pool`.
  - **Doorbell Fusion**: Calls `uring_shim::submit(&ring)` at most once per cycle if `need_submit` is true or if `inflight > 0` and `IORING_SETUP_SQPOLL` has `IORING_SQ_NEED_WAKEUP` observed via `::io_uring_smp_load_acquire(ring.sq.kflags)`.
- **Buffer Recycling**: `release_ingress_buffers_internal`, `release_ingress_buffers_batch`, and `release_ingress_buffer` re-add buffers to `ibr_` and advance the ring; the public variants also check `IORING_SQ_NEED_WAKEUP` (with `io_uring_smp_load_acquire`) or non-SQPOLL mode before submitting.

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    template <typename InboundConduit, typename OutboundConduit, typename PoolType, std::size_t RingEntries = 256>
    class alignas(64) uring_duplex {
    public:
        static constexpr std::size_t BUFFER_STRIDE = 2048;
        static constexpr uint16_t    BGID_INGRESS  = 1;

        explicit uring_duplex(
            int sock,
            InboundConduit& in_conduit,
            OutboundConduit& out_conduit,
            PoolType& pool,
            std::atomic<bool>& running
        );
        ~uring_duplex() noexcept;
        uring_duplex(const uring_duplex&) = delete;
        uring_duplex& operator=(const uring_duplex&) = delete;

        [[nodiscard]] inline bool is_sqpoll_active() const noexcept;
        void prime_multishot_receive() noexcept;
        SLAB_FORCE_INLINE void poll_runtime() noexcept;
        SLAB_FORCE_INLINE void release_ingress_buffers_internal(const core::tagged_pointer* tokens, std::size_t count) noexcept;
        inline void release_ingress_buffers_batch(const core::tagged_pointer* tokens, std::size_t count) noexcept;
        inline void release_ingress_buffer(uint16_t buffer_id) noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
