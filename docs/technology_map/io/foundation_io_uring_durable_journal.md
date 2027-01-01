# Foundation: io_uring_durable_journal.hpp

**Header:** [`include/slabflux/io/io_uring_durable_journal.hpp`](../../../include/slabflux/io/io_uring_durable_journal.hpp)

## 1. Theoretical & Hardware Foundation

`io_uring_durable_journal.hpp` implements a single-producer, page-cache-bypassing durable write-ahead journal over `io_uring` and `O_DIRECT`:

- **VFS Page-Cache Bypass & Sector Alignment:** The backing file is opened with `O_CREAT | O_RDWR | O_DIRECT` and sized via `ftruncate` to `JournalSizeBytes` (default 1 GiB), with a compile-time `static_assert(JournalSizeBytes % SECTOR_SIZE == 0)` (`SECTOR_SIZE = 512`) to satisfy `O_DIRECT` alignment requirements.
- **Pinned HugePage Arena Allocation:** The journal memory arena is mapped with `mmap` attempting `MAP_HUGETLB | MAP_HUGE_2MB | MAP_LOCKED` first, falling back to `MAP_LOCKED` and then unlocked `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE`, followed by `mlock` when `MAP_LOCKED` was requested.
- **SQPOLL Asynchronous Submission & Scalar Watermarks:** An `io_uring` instance (queue depth 256) is initialized with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (clamping `sq_thread_cpu` to `hardware_concurrency() - 1`), falling back to `IORING_SETUP_SQPOLL`. Single-producer progress is tracked with `alignas(64)` scalar counters (`write_cursor_`, `persistent_horizon_`, `submission_pulse_`, `completion_pulse_`) to avoid atomic `lock xadd` overhead, waking the SQPOLL thread via `uring_shim::submit` only when `IORING_SQ_NEED_WAKEUP` is observed on `ring_.sq.kflags`.
- **Explicit Durability Barrier:** `force_flush()` drains all pending write completions via `poll_completions()` and `slabflux::hw::spin_backoff`, submits an `io_uring_prep_fsync` SQE (`uring_sqe_aggregator<EventType>::sync_pulse`), and waits for its CQE via `io_uring_wait_cqe`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/io_uring_durable_journal.hpp`](../../../include/slabflux/io/io_uring_durable_journal.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::io`):**
  - `template <typename T> struct uring_sqe_aggregator`: `write_pulse(io_uring_sqe*, int, T*, uint64_t)` and `sync_pulse(io_uring_sqe*, int)`.
  - `template<typename EventType, size_t JournalSizeBytes = 1073741824> class alignas(64) io_uring_durable_journal`:
    - `static constexpr size_t STRIDE = journal_stream_layout<EventType>::stride`
    - `static constexpr size_t SECTOR_SIZE = 512`
    - Methods: `reset()`, `get_arena_base()`, `reserve_slot()`, `commit_slot(EventType*)`, `commit_slot()`, `commit()`, `force_flush()`, `poll_completions()`, `get_sync_watermark()`.

## 3. References

1. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Archives.
2. **Love, R.** (2010). *Linux Kernel Development*. (`O_DIRECT` block I/O bypassing the VFS page cache).
