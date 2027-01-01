# SlabFlux I/O: io_uring Stream (`slabflux/io/uring_stream.hpp`)

> **Header status:** Umbrella doc: no single `slabflux/io/uring_stream.hpp` exists in `include/`; concrete headers are [`slabflux/io/uring_ingress_stream.hpp`](../../../include/slabflux/io/uring_ingress_stream.hpp), [`slabflux/io/uring_egress_stream.hpp`](../../../include/slabflux/io/uring_egress_stream.hpp), and [`slabflux/io/uring_duplex_stream.hpp`](../../../include/slabflux/io/uring_duplex_stream.hpp). The reference below documents `uring_ingress_stream.hpp`.

## 1. Architectural Overview
Conventional socket `recv()` and `epoll_wait()` loops incur a system call per read (or per batch), copy packet payloads from kernel buffers into user-space memory, and rely on dynamic buffer allocation or lock-protected pools that cause tail-latency jitter. `uring_ingress_stream` (in `namespace slabflux::io`) eliminates these bottlenecks by implementing a zero-syscall, zero-allocation network ingress loop using `io_uring` multishot receive (`IORING_OP_RECV_MULTISHOT`) paired with a registered provided buffer ring (`io_uring_buf_ring`) backed by a pre-allocated DMA-friendly `PoolType` (`slabflux/core/pool.hpp`).

Sitting at the bottom of the SlabFlux ingress stack, the component delegates low-level ring operations to `uring_shim` and forwards validated events to an upstream `PipelineType::dispatch()`. On construction, it initializes an `io_uring` instance (4096 SQ entries, 8192 CQ entries), allocates a page-aligned (4096-byte) buffer ring of 4096 `io_uring_buf` entries, and pre-populates an `EventType** dma_map_` lookup table indexed by buffer ID (`bid`). On the hot path (`poll_hot_path()`), a single-consumer polling loop drains CQEs in batches of 32 without heap allocation, dispatches to `app_pipeline.dispatch()`, and recycles buffers directly back to the provided buffer ring, paired with optional kernel-side `SQPOLL` thread affinity (`IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`).

## 2. Data Structures, Memory Layout & Alignment

### `uring_ingress_stream` Struct
```cpp
template <typename PoolType, typename PipelineType, std::size_t MaxPayloadSize = 2048>
struct alignas(64) uring_ingress_stream
```
- **Type Alias:** `using EventType = std::remove_pointer_t<decltype(std::declval<PoolType&>().make_raw())>;`
- **Constants:** `static constexpr uint16_t BGID_INGRESS = 1;`
- **Alignment:** `alignas(64)` cache-line alignment on the struct; `ibr_` is 4096-byte page-aligned via `::posix_memalign`.
- **Member Fields:**
  - `io_uring ring{}`
  - `PoolType& memory_pool`
  - `PipelineType& app_pipeline`
  - `io_uring_buf_ring* ibr_{nullptr}`
  - `std::size_t br_mask_{0}`
  - `EventType** dma_map_{nullptr}`

## 3. Algorithms, Concurrency & Invariants
1. **Tiered Ring Initialization:**
   - Attempts `::io_uring_queue_init_params(4096, &ring, &params)` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` pinned to `kernel_cpu_core` and `cq_entries = 8192`.
   - Falls back to `IORING_SETUP_SQPOLL` without CPU affinity, and finally to `::io_uring_queue_init(4096, &ring, 0)`. Throws `std::runtime_error` if all attempts fail.
   - Registers `ibr_` with `BGID_INGRESS` via `::io_uring_register_buf_ring()` and populates every slot `0 .. memory_pool.capacity() - 1` using `memory_pool.get_raw_ptr_by_id(i)` (or `get_ptr(i)`), advancing the buffer ring tail.
2. **Multishot Arming (`arm_socket`):**
   - Acquires an SQE, calls `uring_shim::prep_recv_multishot(sqe, socket_fd, nullptr, 0, 0)`, sets `sqe->buf_group = BGID_INGRESS` and `sqe->flags |= IOSQE_BUFFER_SELECT`, and submits.
3. **Hot-Path Drain & Doorbell Fusion (`poll_hot_path`):**
   - Loops calling `uring_shim::peek_batch_cqe(&r, cqes, 32)` until `count == 0`.
   - Prefetches the next CQE's DMA buffer (`_mm_prefetch(..., _MM_HINT_T0)`) when `IORING_CQE_F_BUFFER` is set.
   - Extracts `bid = cqe->flags >> IORING_CQE_BUFFER_SHIFT` and resolves `EventType* req = dma_map[bid]`.
   - When `cqe->res > 0`, records byte length into `req->buffer_length`, `req->payload_length`, or `req->length` (whichever exists).
   - If `req->validate_resonance()` exists and returns `false`, recycles the buffer immediately via `uring_shim::buf_ring_add()` without invoking `app_pipeline`.
   - Advances the CQ (`::io_uring_cq_advance(&r, count)`), dispatches valid requests via `pipe.dispatch(req_batch[i])`, returns their buffers to `ibr`, and calls `uring_shim::buf_ring_advance(ibr, provided_count)`.
   - **Doorbell Fusion:** Submits at most once per batch if `provided_count > 0`, or when `IORING_SETUP_SQPOLL` is active and `::io_uring_smp_load_acquire(r.sq.kflags) & IORING_SQ_NEED_WAKEUP` is set.

## 4. Public API & Signatures
- `uring_ingress_stream(PoolType& p, PipelineType& pipe, unsigned kernel_cpu_core = 3)` (throws `std::runtime_error` on ring/buffer-ring setup failure)
- `~uring_ingress_stream() noexcept`
- `[[nodiscard]] inline bool is_sqpoll_active() const noexcept`
- `void arm_socket(int socket_fd) noexcept`
- `SLAB_FORCE_INLINE void poll_hot_path() noexcept`

## 5. Internal Dependencies
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
