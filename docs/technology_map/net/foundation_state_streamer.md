# Foundation: state_streamer.hpp

**Header:** [`include/slabflux/net/state_streamer.hpp`](../../../include/slabflux/net/state_streamer.hpp)

## 1. Theoretical & Hardware Foundation
- **Page-Cache Bypass (`O_DIRECT`):** Opening the backing file with `O_RDWR | O_CREAT | O_DIRECT` bypasses the OS page cache and avoids double-buffering or page-cache writeback stalls on large state snapshots. `O_SYNC` is omitted so asynchronous DMA writes are driven by `io_uring` without blocking the caller.
- **Asynchronous `io_uring` SQPOLL Offload:** Initializing an 8-entry `io_uring` with `IORING_SETUP_SQPOLL` allows submission queue entries (`io_uring_prep_write`) to be flushed to NVMe/storage asynchronously. A single-slot in-flight guard (`archive_in_flight_`) polls `io_uring_peek_cqe` without blocking, skipping new archival writes while a previous DMA transfer is still active.
- **Branchless Fault Dispatch:** A 256-entry function pointer table (`aphasic_horizon_[256]`) maps status `0` to `execute_valid_stream` (no-op) and non-zero fray codes (such as `0x51` when `io_uring_get_sqe` returns `nullptr`) to `execute_void_stream`, avoiding hot-path error branches.
- **Cache-Line Alignment:** `alignas(64)` isolates the `state_streamer` instance on its own L1 cache line.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/net/state_streamer.hpp`](../../../include/slabflux/net/state_streamer.hpp)
- **Verified Symbols & Invariants:**
  - `template<typename T> class alignas(64) slabflux::net::state_streamer`:
    - `state_streamer(const char* path, size_t size)`: Opens `path` with `O_RDWR | O_CREAT | O_DIRECT`, resizes via `::ftruncate(fd_, size)`, initializes `io_uring` (`8` entries, `IORING_SETUP_SQPOLL`), and populates `aphasic_horizon_[256]`.
    - `archive(const T& data) noexcept` (`SLAB_HOT`): If `archive_in_flight_` is true, checks `io_uring_peek_cqe(&ring_, &cqe)`; if no CQE is ready, returns immediately. Otherwise acquires an SQE with `io_uring_get_sqe(&ring_)`, prepares a write at offset `0` for `size_` bytes via `io_uring_prep_write(sqe, fd_, &data, size_, 0)`, submits via `io_uring_submit(&ring_)`, or sets `fray = 0x51` on SQE exhaustion before dispatching `aphasic_horizon_[fray](this, fray)`.
    - `execute_void_stream(...)`: Records anomalies via `st->tapestry_->engrave_anomaly(fray, 0)` if `tapestry_` is bound.
    - `bind_tapestry(...)`, `~state_streamer()` (`io_uring_queue_exit` and `::close`).

## 3. References
1. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Archives.
2. **Love, R.** (2010). *Linux Kernel Development*. (O_DIRECT and Page Cache bypass semantics).
