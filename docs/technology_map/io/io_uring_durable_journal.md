# SlabFlux I/O: io_uring Durable Journal ([`slabflux/io/io_uring_durable_journal.hpp`](../../../include/slabflux/io/io_uring_durable_journal.hpp))

## 1. Architectural Overview
Naive file-backed event logging using buffered `write()` and periodic `fsync()` pollutes the OS page cache, introduces unpredictable writeback stalls, and forces blocking syscalls on the hot path, while even standard `io_uring` setups can suffer from page-fault jitter, unaligned `O_DIRECT` failures, or atomic counter (`lock xadd`) overhead when counters are shared across threads. `slabflux::io::io_uring_durable_journal` serves as SlabFlux's single-producer, `O_DIRECT` + `io_uring` NVMe event-sourcing persistence layer, allocating a contiguous, page-locked (and HugePage-backed when available) memory arena so upstream execution cores can reserve fixed-stride event slots in-place (`reserve_slot()`) and dispatch asynchronous writes and `fsync` barriers (`commit_slot()`, `force_flush()`) without blocking the producer core.

- **Execution & Concurrency Model**: Designed for single-producer line-rate execution (`write_cursor_`, `persistent_horizon_`, `submission_pulse_`, and `completion_pulse_` are non-atomic scalar counters, eliminating `lock xadd` overhead). Kernel-side submission polling is offloaded to a dedicated `IORING_SETUP_SQPOLL` thread pinned to `sq_core_id` (`IORING_SETUP_SQ_AFF`). Non-copyable and non-movable.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename T> struct uring_sqe_aggregator`**:
  - Stateless SQE synthesis helper with `write_pulse` (`io_uring_prep_write`, setting `addr` as `data64`) and `sync_pulse` (`io_uring_prep_fsync`, setting `0xFFFFFFFFFFFFFFFFULL` as `data64`).
- **`template<typename EventType, size_t JournalSizeBytes = 1073741824> class alignas(64) io_uring_durable_journal`**:
  - **Compile-Time Constraint**: `static_assert(JournalSizeBytes % SECTOR_SIZE == 0, ...)` where `SECTOR_SIZE = 512`, enforcing `O_DIRECT` sector alignment.
  - **Stride**: `STRIDE = journal_stream_layout<EventType>::stride`.
  - **Cache-Line Isolated Watermarks**:
    - `alignas(64) uint64_t write_cursor_{0}` — Next byte offset to reserve.
    - `alignas(64) uint64_t persistent_horizon_{0}` — Byte offset of committed slots.
    - `alignas(64) uint64_t submission_pulse_{0}` — Total SQEs submitted.
    - `alignas(64) uint64_t completion_pulse_{0}` — Total CQEs harvested.
  - **Other Members**: `io_uring ring_`, `int sq_core_id_{-1}`, `int fd_{-1}`, `uint8_t* base_ptr_{nullptr}`.

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Memory Allocation**:
  1. Opens `filepath` with `O_CREAT | O_RDWR | O_DIRECT` (`0666`) and pre-sizes it via `::ftruncate(fd_, JournalSizeBytes)`. Throws `std::runtime_error` if `open` fails.
  2. Allocates `JournalSizeBytes` of anonymous memory with a 3-tier fallback:
     - `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_HUGETLB | MAP_HUGE_2MB | MAP_LOCKED` (if `MAP_HUGETLB` is defined);
     - Standard locked pages (`MAP_POPULATE | MAP_LOCKED`);
     - Standard unlocked pages (`MAP_POPULATE`).
     If `MAP_LOCKED` was requested, also invokes `::mlock(base_ptr_, JournalSizeBytes)`. Throws `std::runtime_error` and closes `fd_` on total `mmap` failure.
  3. Initializes `io_uring` with depth `256` and `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`, clamping `sq_thread_cpu` to `[0, hardware_concurrency() - 1]` (defaulting to `0` if out of range). Falls back to `IORING_SETUP_SQPOLL` without `SQ_AFF` if affinity setup fails; throws `std::runtime_error` and cleans up resources if `io_uring_queue_init_params` still fails.
- **Zero-Copy Slot Reservation & Submission**:
  - `reserve_slot()`: Returns `base_ptr_ + offset` and advances `write_cursor_ += STRIDE`. Returns `nullptr` (without failing) if `offset >= JournalSizeBytes` or `base_ptr_ == nullptr`.
  - `commit_slot(EventType* slot_ptr)`: Obtains an SQE via `uring_shim::get_sqe(&ring_)`. If available, prepares an `io_uring_prep_write` of `sizeof(EventType)` at `slot_ptr - base_ptr_`, wakes the SQPOLL thread via `uring_shim::submit(&ring_)` only if `::io_uring_smp_load_acquire(ring_.sq.kflags) & IORING_SQ_NEED_WAKEUP`, and increments `submission_pulse_`. Always advances `persistent_horizon_ += STRIDE`.
- **Completion Harvesting & Flushing**:
  - `poll_completions()`: Peeks up to 32 CQEs via `uring_shim::peek_batch_cqe(&ring_, cqes, 32)`, advances the CQ ring with `::io_uring_cq_advance`, and adds `count` to `completion_pulse_`.
  - `force_flush()`: Spins with `poll_completions()`, SQPOLL wakeup checks, and `slabflux::hw::spin_backoff` until `completion_pulse_ >= submission_pulse_`. Then acquires an SQE (spinning if the SQ ring is full), submits `Aggregator::sync_pulse(sqe, fd_)` (`fsync`), and blocks on `io_uring_wait_cqe`. Throws `std::runtime_error` if `wait_cqe` fails or `cqe->res < 0`.
- **Destruction**:
  - Calls `force_flush()` inside a `try/catch(...)` block to preserve `noexcept`, truncates `fd_` to `persistent_horizon_`, unmaps `base_ptr_`, closes `fd_`, and calls `io_uring_queue_exit(&ring_)` if `ring_.ring_fd > 0`.

## 4. Public API & Signatures
- `template <typename T> struct uring_sqe_aggregator`
  - `static SLAB_FORCE_INLINE void write_pulse(io_uring_sqe* sqe, int fd, T* addr, uint64_t offset) noexcept`
  - `static SLAB_FORCE_INLINE void sync_pulse(io_uring_sqe* sqe, int fd) noexcept`
- `template<typename EventType, size_t JournalSizeBytes = 1073741824> class alignas(64) io_uring_durable_journal`
  - `explicit io_uring_durable_journal(const char* filepath, int sq_core_id)`
  - `~io_uring_durable_journal() noexcept`
  - `io_uring_durable_journal(const io_uring_durable_journal&) = delete`
  - `io_uring_durable_journal& operator=(const io_uring_durable_journal&) = delete`
  - `SLAB_FORCE_INLINE void reset() noexcept` — Resets `write_cursor_`, `persistent_horizon_`, `submission_pulse_`, and `completion_pulse_` to `0`.
  - `[[nodiscard]] inline uint8_t* get_arena_base() const noexcept`
  - `[[nodiscard]] SLAB_FORCE_INLINE EventType* reserve_slot() noexcept`
  - `SLAB_FORCE_INLINE void commit_slot(EventType* slot_ptr) noexcept`
  - `SLAB_FORCE_INLINE void commit_slot() noexcept` — Commits the most recently reserved slot (`write_cursor_ - STRIDE`).
  - `SLAB_FORCE_INLINE void commit() noexcept` — Alias for `commit_slot()`.
  - `void force_flush()` — Waits for all submitted writes and executes a synchronous `io_uring` `fsync`.
  - `SLAB_FORCE_INLINE void poll_completions() noexcept`
  - `[[nodiscard]] SLAB_FORCE_INLINE uint64_t get_sync_watermark() const noexcept` — Returns `persistent_horizon_`.

## 5. Internal Dependencies
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/hw/spin_backoff.hpp`](../../../include/slabflux/hw/spin_backoff.hpp)
- [`slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
