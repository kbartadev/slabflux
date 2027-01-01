# SlabFlux Core: Fused Nexus Node ([`fused_nexus_node.hpp`](../../../include/slabflux/core/fused_nexus_node.hpp))

## 1. Architectural Role
`fused_nexus_node` (`namespace slabflux::core`) implements kernel-bypass network ingress over Linux `io_uring`. It composes `net::server_ingress` for `io_uring` lifecycle management and binds a `pinned_allocator_spsc` memory pool to an `io_uring_buf_ring` for zero-copy multishot receive (`io_uring_prep_recv_multishot`), dispatching received frames directly into `PipelineLogic`.

## 2. Core Components & API Quick-Reference
- **`template<typename EventType, size_t Capacity, typename PipelineLogic> class alignas(64) fused_nexus_node`**:
  - **Constructor**: `fused_nexus_node(pinned_allocator_spsc<EventType, Capacity>& pool, PipelineLogic& logic, int sock_fd, int sq_core_id, void* aux_buf = nullptr, size_t aux_len = 0)`
    - Initializes `net::server_ingress ingress_(Capacity, sq_core_id, -1, Capacity * 2)`.
    - On Linux (`#ifdef __linux__`): sets up `io_uring_buf_ring` (`BUFFER_GROUP_ID = 1`), populates `Capacity` buffers from `mem_pool_`, registers `sock_fd_` (`io_uring_register_files`), registers `mem_pool_` and optional `aux_buf` (`io_uring_register_buffers`), and arms `io_uring_prep_recv_multishot` with `IOSQE_BUFFER_SELECT | IOSQE_FIXED_FILE`.
  - **Destructor**: `~fused_nexus_node()` frees `buf_ring_` via `io_uring_free_buf_ring`. Non-copyable.
  - **Polling & Telemetry**:
    - `inline void poll() noexcept` — Reads `cq_khead_` / `cq_ktail_` via `io_uring_smp_load_acquire`; submits pending SQEs if empty; prefetches next CQE (`_mm_prefetch(..., _MM_HINT_T0)`); invokes `logic_.on_raw_frame(ev, res)` on `res > 0`. On drop, increments `alignas(64) uint64_t full_drop_count_`, optionally calls `logic_.on_conduit_full_drop()`, and frees `ev` back to `mem_pool_`. Recycles buffers to `buf_ring_`, calls `replenish_rx_buffers()`, and advances `buf_ring_`.
    - `[[nodiscard]] uint64_t get_full_drop_count() const noexcept`
    - `io_uring& get_ring() noexcept` (Linux only)
    - `int get_ring_fd() const noexcept`

## 3. Integration & Constraints
- **Platform & Privileges**: `io_uring` buffer-ring setup, fixed-file/fixed-buffer registration, and multishot recv are guarded by `#ifdef __linux__` and require sufficient `RLIMIT_MEMLOCK` for `io_uring_register_buffers`.
- **Telemetry Isolation**: `full_drop_count_` is `alignas(64)` to avoid RFO stalls on the hot polling loop.
- **Header & Sibling Docs**:
  - [`include/slabflux/core/fused_nexus_node.hpp`](../../../include/slabflux/core/fused_nexus_node.hpp)
  - Sibling docs: [fused_nexus_node.md](fused_nexus_node.md), [fused_nexus_node_foundation.md](fused_nexus_node_foundation.md)
