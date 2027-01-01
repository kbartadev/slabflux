# Foundation: Sovereign Snapshot Engine ([`slabflux/core/snapshot_engine.hpp`](../../../include/slabflux/core/snapshot_engine.hpp))

## 1. Theoretical & Hardware Foundation
Persisting large in-memory state to NVMe without blocking the hot-path compute loop requires bypassing kernel page-cache buffering and synchronous write stalls. `slabflux::compute::snapshot_manager` combines `O_DIRECT` alignment with asynchronous `io_uring` submission:

- **Block-Aligned Direct I/O**: Enforces `static_assert(alignof(StateLogic) >= 4096)` and `static_assert(sizeof(StateLogic) % 512 == 0)` so `StateLogic` satisfies `O_DIRECT` page-alignment and logical-block-size constraints. The snapshot file is opened with `O_CREAT | O_RDWR | O_DIRECT | O_SYNC`.
- **Asynchronous `io_uring` with `SQPOLL`**: Initializes a 16-entry `io_uring` instance with `IORING_SETUP_SQPOLL`, and allocates a 2 MB-aligned pinned region (`MAP_HUGETLB | MAP_HUGE_2MB | MAP_POPULATE | MAP_LOCKED`, falling back to standard locked pages, plus `madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)`) registered via `io_uring_register_buffers`.
- **Non-Overlapping Gathered Write (`writev`)**: `async_snapshot(const StateLogic& live_state, uint64_t lsn)` checks `io_uring_peek_cqe` when `snapshot_in_flight_` is true and returns immediately if the previous I/O is still pending. Otherwise, it writes `header_lsn_` (`alignas(4096)`) and `live_state` directly via `io_uring_prep_writev` and `io_uring_submit` with zero intermediate `memcpy` (assuming `live_state` is a stable read-only replica during the I/O cycle).
- **Recovery**: `restore(StateLogic& target_state)` reads the persisted state back via `::pread(fd_, &target_state, sizeof(StateLogic), sizeof(uint64_t))`.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/snapshot_engine.hpp`](../../../include/slabflux/core/snapshot_engine.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::compute::snapshot_manager<StateLogic>`: `static_assert(alignof(StateLogic) >= 4096)` and `static_assert(sizeof(StateLogic) % 512 == 0)`.
  - `io_uring ring_`, `IORING_SETUP_SQPOLL`, `io_uring_register_buffers`, `io_uring_peek_cqe`, `io_uring_cqe_seen`, `io_uring_prep_writev`, `io_uring_submit`.
  - `alignas(4096) uint64_t header_lsn_{0}`, `iovec write_vecs_[2]`, `bool snapshot_in_flight_{false}`.
  - `async_snapshot(const StateLogic& live_state, uint64_t lsn)` (`SLAB_HOT`) and `restore(StateLogic& target_state)` (`SLAB_COLD`).

## 3. References
1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*.
2. **Mohan, C., Haderle, D., Lindsay, B., Pirahesh, H., & Schwarz, P.** (1992). *ARIES: A Transaction Recovery Method Supporting Fine-Granularity Locking and Partial Rollbacks Using Write-Ahead Logging*. ACM Transactions on Database Systems.
