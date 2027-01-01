# SlabFlux I/O: uring_ingress ([`slabflux/io/uring_ingress.hpp`](../../../include/slabflux/io/uring_ingress.hpp))

## 1. Architectural Overview
Traditional `epoll` + `recv()` loops require separate readiness and read syscalls, copy packet data from kernel socket buffers, and risk pool fragmentation or cache misses when buffers are allocated dynamically per packet. Designed as the architectural mirror of `uring_egress`, `uring_ingress` (in `namespace slabflux::io`) is SlabFlux's high-velocity unidirectional Linux `io_uring` ingress boundary for handing off inbound socket traffic to decoupled worker threads via a lock-free conduit.

It combines a single `SQPOLL` + `COOP_TASKRUN` + `SINGLE_ISSUER` ring with a kernel-registered provided buffer ring (`io_uring_buf_ring`) over pre-populated `mmap` memory and multishot `recv` (`prep_recv_multishot`). Incoming packets are ingested directly into the `mmap` region with zero hot-path allocations, and packed `core::tagged_pointer` tokens are pushed into `TargetConduit` for downstream worker consumption.

## 2. Data Structures, Memory Layout & Alignment
- **Template**: `template <typename TargetConduit, std::size_t TotalEntries = 512> class alignas(64) uring_ingress`
- **Compile-time constraint**: `static_assert((TotalEntries & (TotalEntries - 1)) == 0, "io_uring ring density must be power of 2");`
- **Public constants**:
  - `BUFFER_STRIDE = 2048`
  - `BGID_INGRESS = 1`
- **Private constants & members**:
  - `MAX_BURST_SIZE = 32`
  - `int socket_fd_{-1}`
  - `io_uring ring_{}`
  - `TargetConduit& conduit_`
  - `std::atomic<bool>& running_sentinel_`
  - `io_uring_buf_ring* ibr_{nullptr}` — 4096-byte aligned provided buffer ring descriptor table.
  - `char* cached_pool_base_{nullptr}` — `mmap` (`PROT_READ | PROT_WRITE`, `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE`) buffer region of `TotalEntries * BUFFER_STRIDE` bytes, with DMA targets offset by `offsetof(transport::raw_tcp_frame, data)`.
  - `std::size_t br_mask_{0}`
  - `bool valid_{false}`
  - `alignas(64) uint64_t total_ingressed_{0}` — Cache-line isolated total ingressed packet counter.

## 3. Algorithms, Concurrency & Invariants
- **Initialization**: Initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER` (`sq_thread_idle = 2000`). If successful, sets `valid_ = true`, calls `setup_provided_buffer_ring()`, and arms `prime_multishot_receive()` (`user_data = 0xFFFFFFFFFFFFFFFFULL`, `IOSQE_BUFFER_SELECT`, `buf_group = BGID_INGRESS`). If `io_uring_queue_init_params` fails, `valid_` remains `false` and `poll_ingress()` becomes a no-op.
- **Ingress Poll (`poll_ingress()`)**:
  - Returns early if `!valid_`.
  - Drains CQEs in batches of `MAX_BURST_SIZE` (32) via `uring_shim::peek_batch_cqe` until empty.
  - Prefetches the next CQE's buffer (`_mm_prefetch(pool_ptr + ((nf >> IORING_CQE_BUFFER_SHIFT) << 11), _MM_HINT_T0)`).
  - Extracts `bid = flags >> IORING_CQE_BUFFER_SHIFT`, locates `raw_tcp_frame*`, writes `payload_length = res` and `connection_id = socket_fd_`, packs `(bid, frame)` into `core::tagged_pointer`, optionally calls `embed_symmetry` or `anchor_to_lightcone`, and tracks `terminated = true` if `res <= 0 && res != -EAGAIN`.
  - Advances CQ (`::io_uring_cq_advance`) and pushes `token_batch` via `conduit.push_batch`. If `pushed < count` (backpressure), immediately recycles unpushed buffers via `release_ingress_buffers_internal` and wakes `SQPOLL` if `IORING_SQ_NEED_WAKEUP` is set.
  - **Auto-reprime & Doorbell**: If `terminated && running_sentinel_.load(std::memory_order_relaxed)`, calls `prime_multishot_receive()` and sets `need_submit = true`. Submits once via `uring_shim::submit(&ring)` if `need_submit` or `IORING_SQ_NEED_WAKEUP` (observed via `io_uring_smp_load_acquire`).
- **Buffer Recycling**: `release_ingress_buffers_internal`, `release_ingress_buffers_batch`, and `release_ingress_buffer` return `bid` slots back to `ibr_` and advance the provided buffer ring cursor.

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    template <typename TargetConduit, std::size_t TotalEntries = 512>
    class alignas(64) uring_ingress {
    public:
        static constexpr std::size_t BUFFER_STRIDE = 2048;
        static constexpr uint16_t    BGID_INGRESS  = 1;

        explicit uring_ingress(int sock, TargetConduit& conduit, std::atomic<bool>& running);
        ~uring_ingress() noexcept;

        [[nodiscard]] inline bool is_sqpoll_active() const noexcept;
        inline void poll_ingress() noexcept;
        SLAB_FORCE_INLINE void release_ingress_buffers_internal(const core::tagged_pointer* tokens, std::size_t count) noexcept;
        inline void release_ingress_buffers_batch(const core::tagged_pointer* tokens, std::size_t count) noexcept;
        inline void release_ingress_buffer(uint16_t bid) noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
