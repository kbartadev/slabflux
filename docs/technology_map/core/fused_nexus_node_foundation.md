# Foundation: Fused Nexus Node ([`slabflux/core/fused_nexus_node.hpp`](../../../include/slabflux/core/fused_nexus_node.hpp))

## 1. Theoretical & Hardware Foundation
- **Kernel-Bypass Ring Ingestion (`io_uring`)**: Traditional socket I/O incurs syscall overhead (`recv`/`read`) and user/kernel buffer copies per packet. `io_uring` exposes shared-memory submission (SQ) and completion (CQ) rings between user space and the Linux kernel, allowing user space to poll completions directly via acquire/release loads on shared ring indices without entering the kernel on idle or batched paths.
- **Multishot Receive & Provided Buffer Rings**: With `io_uring_buf_ring` and `io_uring_prep_recv_multishot`, a single submission entry continuously receives incoming socket data into pre-registered buffer-group slots selected by the kernel (`IOSQE_BUFFER_SELECT`), avoiding per-packet SQE resubmission.
- **Fixed Files, Fixed Buffers, and Cache Prefetching**: Registering the socket file descriptor (`io_uring_register_files` with `IOSQE_FIXED_FILE`) and the DMA/pinned memory pool (`io_uring_register_buffers`) avoids per-operation FD table lookups and page pinning. In the CQE drain loop, `_mm_prefetch(..., _MM_HINT_T0)` warms the next CQE into L1 cache, and `full_drop_count_` is `alignas(64)`-isolated to avoid false sharing with hot polling state.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/fused_nexus_node.hpp`](../../../include/slabflux/core/fused_nexus_node.hpp) (composes `slabflux/net/server_ingress.hpp` and `slabflux/core/pinned_allocator_spsc.hpp`).
- **Verified Symbols & Invariants**:
  - `template<typename EventType, size_t Capacity, typename PipelineLogic> class alignas(64) fused_nexus_node` in `namespace slabflux::core` (non-copyable).
  - **Construction & Ring Setup** (under `#ifdef __linux__`):
    - Initializes `net::server_ingress ingress_(Capacity, sq_core_id, -1, Capacity * 2)` and caches raw CQ pointers (`cq_khead_`, `cq_ktail_`, `cq_cqes_`, `cq_ring_mask_`).
    - Allocates and populates an `io_uring_buf_ring` (`BUFFER_GROUP_ID = 1`) via `io_uring_setup_buf_ring`, `io_uring_buf_ring_add`, and `io_uring_buf_ring_advance` for all `Capacity` slots of `mem_pool_`.
    - Registers `sock_fd_` via `io_uring_register_files` (if `sock_fd_ >= 0`) and registers `mem_pool_` (plus optional `aux_buf`) via `io_uring_register_buffers`.
    - Calls `arm_multishot_recv()`, which prepares `io_uring_prep_recv_multishot` with `IOSQE_BUFFER_SELECT | IOSQE_FIXED_FILE` and `buf_group = BUFFER_GROUP_ID`.
  - **Hot Poll Loop (`poll()`)**:
    - Reads `cq_khead_` and `cq_ktail_` via `io_uring_smp_load_acquire`; if empty, submits any pending SQEs (`io_uring_sq_ready` / `io_uring_submit`).
    - Iterates CQEs with `_mm_prefetch` (`_MM_HINT_T0`) on the next CQE, resolves buffer ID `bid = cqe->flags >> IORING_CQE_BUFFER_SHIFT` to `EventType* ev = mem_pool_.get_ptr(bid)`, and dispatches `logic_.on_raw_frame(ev, res)`.
    - On admission failure, increments `full_drop_count_`, optionally calls `logic_.on_conduit_full_drop()`, and returns `ev` via `mem_pool_.free(ev)`.
    - Returns buffers to `buf_ring_`, updates `cq_khead_` with `io_uring_smp_store_release`, calls `replenish_rx_buffers()` (using `io_uring_prep_read_fixed` and `std::atomic_thread_fence(std::memory_order_release)`), and advances `buf_ring_`.
  - **Accessors**: `get_full_drop_count()`, `get_ring()`, `get_ring_fd()`.

## 3. References
1. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Engineering Documentation.
2. **Corbet, J.** (2019). *Ringing in a new asynchronous I/O API*. LWN.net.
3. **Silberschatz, A., Galvin, P. B., & Gagne, G.** (2018). *Operating System Concepts*. (Context switch latency and Kernel-User boundary crossings).
