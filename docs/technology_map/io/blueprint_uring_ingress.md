# Blueprint: uring_ingress.hpp

**Header:** [`include/slabflux/io/uring_ingress.hpp`](../../../include/slabflux/io/uring_ingress.hpp)

## 1. Architectural Role
`slabflux::io::uring_ingress` is a Linux `io_uring` network ingress engine using multishot `recv` (`prep_recv_multishot` with `IOSQE_BUFFER_SELECT`) and a registered Provided Buffer Ring (`io_uring_buf_ring`). It ingests incoming payloads directly into `transport::raw_tcp_frame` slots in an `mmap`-backed buffer pool and pushes `core::tagged_pointer` (or wrapper) tokens in bursts into a `TargetConduit`.

## 2. Core Components & API Quick-Reference

### `template <typename TargetConduit, std::size_t TotalEntries = 512> class alignas(64) uring_ingress`
- **Compile-time constraint:** `static_assert((TotalEntries & (TotalEntries - 1)) == 0, ...)` — `TotalEntries` must be a power of 2.
- **Constants:**
  - `static constexpr std::size_t BUFFER_STRIDE = 2048`
  - `static constexpr uint16_t BGID_INGRESS = 1`
  - `static constexpr std::size_t MAX_BURST_SIZE = 32` (private)
- **Constructor / Destructor:**
  - `explicit uring_ingress(int sock, TargetConduit& conduit, std::atomic<bool>& running)`
    Initializes `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN | IORING_SETUP_SINGLE_ISSUER` (`sq_thread_idle = 2000`), allocates a 4096-aligned `io_uring_buf_ring` (`posix_memalign`) and `TotalEntries * BUFFER_STRIDE` pool (`mmap` with `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE`), registers the buffer ring (`io_uring_register_buf_ring`), populates DMA pointers at `base + offsetof(transport::raw_tcp_frame, data)`, and primes a multishot receive SQE (`user_data = 0xFFFFFFFFFFFFFFFFULL`).
  - `~uring_ingress() noexcept` unregisters the buffer ring, frees `ibr_`, unmaps `cached_pool_base_`, and calls `io_uring_queue_exit`.
- **Key Methods:**
  - `[[nodiscard]] inline bool is_sqpoll_active() const noexcept` — Checks `(ring_.flags & IORING_SETUP_SQPOLL) != 0`.
  - `inline void poll_ingress() noexcept` — Drains CQEs in batches of up to `MAX_BURST_SIZE` (`uring_shim::peek_batch_cqe`) until dry:
    - Prefetches the next buffer slot (`_mm_prefetch(..., _MM_HINT_T0)`).
    - Extracts buffer ID (`flags >> IORING_CQE_BUFFER_SHIFT`), populates `frame->payload_length` and `frame->connection_id = socket_fd_`, and packs `core::tagged_pointer::pack(bid, frame)` (with optional `embed_symmetry` or `anchor_to_lightcone` if supported by `TargetConduit::value_type`).
    - Advances CQ (`io_uring_cq_advance`) and pushes the batch to `conduit_.push_batch(...)`. Any unpushed tail is immediately recycled via `release_ingress_buffers_internal`.
    - Re-primes multishot receive if `res <= 0 && res != -EAGAIN` while `running_sentinel_` is true, and wakes `SQPOLL` via `uring_shim::submit` only when `IORING_SQ_NEED_WAKEUP` is set.
  - `SLAB_FORCE_INLINE void release_ingress_buffers_internal(const core::tagged_pointer* tokens, std::size_t count) noexcept` — Recycles a batch of buffer IDs to `ibr_` without submitting.
  - `inline void release_ingress_buffers_batch(const core::tagged_pointer* tokens, std::size_t count) noexcept` — Recycles a batch and submits if `IORING_SQ_NEED_WAKEUP` is set.
  - `inline void release_ingress_buffer(uint16_t bid) noexcept` — Recycles a single buffer ID to `ibr_` and wakes `SQPOLL` if needed.

## 3. Integration & Constraints
- **Alignment & Stride:** `alignas(64)` class and `alignas(64) uint64_t total_ingressed_`. Buffer slots are indexed via `bid << 11` (`BUFFER_STRIDE = 2048`), requiring `sizeof(transport::raw_tcp_frame) <= 2048`.
- **Single-Issuer Threading:** Configured with `IORING_SETUP_SINGLE_ISSUER` and `IORING_SETUP_COOP_TASKRUN`; `poll_ingress()` and buffer recycling must be driven from the owning ingress thread.
- **Header:** [`include/slabflux/io/uring_ingress.hpp`](../../../include/slabflux/io/uring_ingress.hpp)
- **Dependencies:** `<liburing.h>`, `slabflux/io/uring_shim.hpp`, `slabflux/core/hot_path_alignment.hpp`, `slabflux/core/memory.hpp`, `slabflux/transport/wire_protocol.hpp`
