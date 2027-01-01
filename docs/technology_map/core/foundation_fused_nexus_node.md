# Foundation: fused_nexus_node.hpp

**Header:** [`include/slabflux/core/fused_nexus_node.hpp`](../../../include/slabflux/core/fused_nexus_node.hpp)

## 1. Theoretical & Hardware Foundation

High-frequency network ingestion over standard POSIX `recv()` incurs per-packet syscall transitions, kernel-to-user copies, and buffer-management overhead. Linux `io_uring` eliminates per-I/O syscalls by sharing lock-free Submission Queue (SQ) and Completion Queue (CQ) ring buffers between user space and the kernel.

`fused_nexus_node` combines three `io_uring` mechanisms for zero-copy, low-overhead ingress:
- **Multishot Receive (`io_uring_prep_recv_multishot`) with Provided Buffer Rings (`io_uring_buf_ring`)**: A single SQE arms persistent socket receives using `IOSQE_BUFFER_SELECT` and `IOSQE_FIXED_FILE`. Incoming frames are placed directly into pre-registered pool buffers without re-submitting an SQE per packet.
- **Fixed File & Fixed Buffer Registration**: Registering the socket descriptor (`io_uring_register_files`) and memory pool (`io_uring_register_buffers`) avoids per-operation file-table lookups and page pinning.
- **Acquire/Release Ring Polling & Prefetching**: The user-space poll loop reads `cq.khead` and `cq.ktail` with `io_uring_smp_load_acquire`, prefetches the next CQE (`_mm_prefetch(..., _MM_HINT_T0)`), dispatches the frame, recycles the buffer into the `buf_ring`, and publishes the updated head with `io_uring_smp_store_release`.
- **Cache-Line Isolation**: The node class and its `full_drop_count_` telemetry counter are `alignas(64)` to prevent false sharing / Request-For-Ownership (RFO) stalls on the hot poll loop.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/fused_nexus_node.hpp`](../../../include/slabflux/core/fused_nexus_node.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::core`):**
  - `template<typename EventType, size_t Capacity, typename PipelineLogic> class alignas(64) fused_nexus_node`:
    - Composes `pinned_allocator_spsc<EventType, Capacity>& mem_pool_`, `PipelineLogic& logic_`, `int sock_fd_`, and `net::server_ingress ingress_` (initialized with `(Capacity, sq_core_id, -1, Capacity * 2)`).
    - `static constexpr uint16_t BUFFER_GROUP_ID = 1`.
    - `alignas(64) uint64_t full_drop_count_{0}` exposed via `get_full_drop_count() const noexcept`.
    - Non-copyable (`fused_nexus_node(const fused_nexus_node&) = delete`, `operator=` deleted).
    - Constructor (under `#ifdef __linux__`): sets up `io_uring_setup_buf_ring`, populates `Capacity` buffers via `io_uring_buf_ring_add` and `io_uring_buf_ring_advance`, registers `sock_fd_` via `io_uring_register_files` (when `sock_fd_ >= 0`), registers `mem_pool_` (and optional `aux_buf`) via `io_uring_register_buffers`, and calls `arm_multishot_recv()`.
    - Destructor: releases `buf_ring_` via `io_uring_free_buf_ring`.
    - `poll() noexcept`: polls CQEs via `io_uring_smp_load_acquire`, extracts buffer ID via `cqe->flags >> IORING_CQE_BUFFER_SHIFT`, invokes `logic_.on_raw_frame(ev, res)` (incrementing `full_drop_count_` and optionally calling `logic_.on_conduit_full_drop()` on rejection), returns buffers to `buf_ring_`, updates `cq_khead_` via `io_uring_smp_store_release`, calls `replenish_rx_buffers()` (`io_uring_prep_read_fixed` + `std::atomic_thread_fence(std::memory_order_release)` + `io_uring_submit`), and advances `buf_ring_`.
    - `get_ring() noexcept` (Linux) and `get_ring_fd() const noexcept`.

## 3. References

1. Axboe, Jens. "Efficient IO with io_uring", Oracle, 2019.
