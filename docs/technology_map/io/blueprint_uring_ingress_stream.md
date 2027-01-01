# Blueprint: uring_ingress_stream.hpp

**Header:** [`include/slabflux/io/uring_ingress_stream.hpp`](../../../include/slabflux/io/uring_ingress_stream.hpp)

## 1. Architectural Role
`slabflux::io::uring_ingress_stream` is a kernel-bypass `io_uring` ingestion engine that pairs a 4096-entry Provided Buffer Ring (`BGID_INGRESS = 1`) backed directly by a `PoolType` memory pool with multishot `recv` (`prep_recv_multishot`). Completed receives are dispatched directly to `PipelineType::dispatch(EventType*)` and immediately recycled back into the buffer ring.

## 2. Core Components & API Quick-Reference

### `template <typename PoolType, typename PipelineType, std::size_t MaxPayloadSize = 2048> struct alignas(64) uring_ingress_stream`
- **Type Alias:** `using EventType = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>;`
- **Constant:** `static constexpr uint16_t BGID_INGRESS = 1;`
- **Members:** `io_uring ring{}`, `PoolType& memory_pool`, `PipelineType& app_pipeline`, `io_uring_buf_ring* ibr_`, `std::size_t br_mask_`, `EventType** dma_map_`.
- **Constructor / Destructor:**
  - `uring_ingress_stream(PoolType& p, PipelineType& pipe, unsigned kernel_cpu_core = 3)`
    Initializes a 4096-entry `io_uring` (`cq_entries = 8192`), attempting `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `kernel_cpu_core`, falling back to `IORING_SETUP_SQPOLL`, then standard `io_uring_queue_init(4096, ...)`. Allocates and registers a 4096-entry `io_uring_buf_ring`, populates `dma_map_` from `memory_pool.get_raw_ptr_by_id(i)` (or `get_ptr(i)`), and registers all `memory_pool.capacity()` buffers of size `MaxPayloadSize`.
  - `~uring_ingress_stream() noexcept` unregisters the buffer ring, frees `ibr_`, deletes `dma_map_`, and exits the ring.
- **Key Methods:**
  - `[[nodiscard]] inline bool is_sqpoll_active() const noexcept` — Returns `(ring.flags & IORING_SETUP_SQPOLL) != 0`.
  - `void arm_socket(int socket_fd) noexcept` — Prepares a multishot receive SQE (`uring_shim::prep_recv_multishot`) with `IOSQE_BUFFER_SELECT` and `buf_group = BGID_INGRESS`, then calls `uring_shim::submit(&ring)`.
  - `SLAB_FORCE_INLINE void poll_hot_path() noexcept` — Drains CQEs in batches of 32 (`uring_shim::peek_batch_cqe`) until dry:
    - Prefetches the next `dma_map[bid]` entry.
    - For CQEs with `IORING_CQE_F_BUFFER` and `cqe->res > 0`: sets `buffer_length`, `payload_length`, or `length` (whichever exists on `EventType`), runs optional `req->validate_resonance()`, and collects valid requests.
    - Advances CQ (`io_uring_cq_advance`), calls `app_pipeline.dispatch(req_batch[i])` for each valid request, returns all processed/dropped buffers to `ibr_` via `uring_shim::buf_ring_add` + `buf_ring_advance`, and submits (`uring_shim::submit(&r)`) when buffers were returned or `IORING_SQ_NEED_WAKEUP` is set.

## 3. Integration & Constraints
- **Pool Capacity:** `memory_pool.capacity()` must not exceed 4096 (the registered buffer ring size) and buffer IDs must fit in `uint16_t`.
- **Zero-Copy Lifecycle:** Buffers are recycled immediately after `app_pipeline.dispatch(req_batch[i])` returns; `app_pipeline.dispatch` must process synchronously and must not retain pointers to `EventType*` after returning.
- **Alignment:** `alignas(64)` struct layout.
- **Header:** [`include/slabflux/io/uring_ingress_stream.hpp`](../../../include/slabflux/io/uring_ingress_stream.hpp)
- **Dependencies:** `<liburing.h>`, `slabflux/io/uring_shim.hpp`, `slabflux/core/hot_path_alignment.hpp`, `slabflux/core/pool.hpp`
