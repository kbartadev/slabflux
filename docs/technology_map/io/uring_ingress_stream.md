# SlabFlux I/O: io_uring Ingress Stream ([`slabflux/io/uring_ingress_stream.hpp`](../../../include/slabflux/io/uring_ingress_stream.hpp))

## 1. Architectural Overview
Passing inbound stream payloads through an intermediate conduit adds queuing latency when the downstream pipeline can process events synchronously on the I/O thread, while standard `recv()` loops suffer from per-read syscalls and dynamic buffer management overhead. `uring_ingress_stream` (in `namespace slabflux::io`) addresses this as SlabFlux's stream-oriented Linux `io_uring` ingress engine for low-latency ingestion where processing executes inline on the I/O core.

Binding a `PoolType` directly to an `app_pipeline` (`PipelineType`), it pre-registers every slot of `memory_pool` into a 4096-entry kernel provided buffer ring (`io_uring_buf_ring`) and arms multishot `recv` on a socket. In `poll_hot_path()`, it validates incoming `EventType*` payloads and dispatches them synchronously to `app_pipeline.dispatch(...)` before immediately recycling the buffers back to the kernel.

## 2. Data Structures, Memory Layout & Alignment
- **Template**: `template <typename PoolType, typename PipelineType, std::size_t MaxPayloadSize = 2048> struct alignas(64) uring_ingress_stream`
- **Type alias**: `using EventType = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>;`
- **Constant**: `static constexpr uint16_t BGID_INGRESS = 1;`
- **Members**:
  - `io_uring ring{}`
  - `PoolType& memory_pool`
  - `PipelineType& app_pipeline`
  - `io_uring_buf_ring* ibr_{nullptr}` — 4096-byte aligned (`posix_memalign`) provided buffer ring with 4096 `io_uring_buf` entries.
  - `std::size_t br_mask_{0}`
  - `EventType** dma_map_{nullptr}` — Array of size `memory_pool.capacity()` mapping buffer IDs to `EventType*`.

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Registration**:
  - Initializes `io_uring` (4096 SQ entries, `cq_entries = 8192`) with fallback chain: `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (`sq_thread_cpu = kernel_cpu_core`) -> `IORING_SETUP_SQPOLL` -> `::io_uring_queue_init(4096, &ring, 0)` (throws `std::runtime_error` on failure).
  - Registers 4096-entry `ibr_` under `BGID_INGRESS = 1` and populates `memory_pool.capacity()` descriptors using `get_raw_ptr_by_id(i)` or `get_ptr(i)`, advancing `ibr_` by `memory_pool.capacity()`.
- **Socket Arming (`arm_socket(int socket_fd)`)**:
  - Acquires an SQE, prepares `uring_shim::prep_recv_multishot(sqe, socket_fd, nullptr, 0, 0)` with `buf_group = BGID_INGRESS` and `IOSQE_BUFFER_SELECT`, and submits immediately.
- **Hot-Path Poll (`poll_hot_path()`)**:
  - Drains CQEs in batches of 32 (`uring_shim::peek_batch_cqe`) until empty.
  - Prefetches the next CQE's `EventType*` via `_mm_prefetch(reinterpret_cast<const char*>(dma_map[nf >> IORING_CQE_BUFFER_SHIFT]), _MM_HINT_T0)`.
  - For each CQE with `IORING_CQE_F_BUFFER`:
    - Looks up `req = dma_map[bid]`. If `cqe->res > 0`, sets `req->buffer_length` / `payload_length` / `length = cqe->res`.
    - **Symplectic Resonance Fencing**: If `req->validate_resonance()` exists and returns `false`, recycles the buffer immediately to `ibr_` without invoking `app_pipeline`.
    - Otherwise queues `(req, bid)` into `req_batch` / `bid_batch`. On `cqe->res <= 0`, recycles the buffer immediately.
  - Advances CQ (`::io_uring_cq_advance`), dispatches each valid request to `pipe.dispatch(req_batch[i])` and immediately re-adds it to `ibr_`, advances `ibr_` by `provided_count`, and triggers `uring_shim::submit(&r)` if `provided_count > 0` or if `IORING_SETUP_SQPOLL` needs wakeup (`::io_uring_smp_load_acquire(r.sq.kflags) & IORING_SQ_NEED_WAKEUP`).

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    template <typename PoolType, typename PipelineType, std::size_t MaxPayloadSize = 2048>
    struct alignas(64) uring_ingress_stream {
        using EventType = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>;
        static constexpr uint16_t BGID_INGRESS = 1;

        uring_ingress_stream(PoolType& p, PipelineType& pipe, unsigned kernel_cpu_core = 3);
        ~uring_ingress_stream() noexcept;

        [[nodiscard]] inline bool is_sqpoll_active() const noexcept;
        void arm_socket(int socket_fd) noexcept;
        SLAB_FORCE_INLINE void poll_hot_path() noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
