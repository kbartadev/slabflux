# Blueprint: io_uring_durable_journal.hpp

**Header:** [`include/slabflux/io/io_uring_durable_journal.hpp`](../../../include/slabflux/io/io_uring_durable_journal.hpp)

## 1. Architectural Role

`io_uring_durable_journal` provides an asynchronous, `O_DIRECT` + `io_uring` SQPOLL persistence layer backed by a pre-allocated memory arena, allowing single-producer event writes to be dispatched to NVMe storage without blocking the compute path.

## 2. Core Components & API Quick-Reference

- **Namespace:** `slabflux::io`
- **Helper:** `template <typename T> struct uring_sqe_aggregator`
  - `static SLAB_FORCE_INLINE void write_pulse(io_uring_sqe* sqe, int fd, T* addr, uint64_t offset) noexcept`: prepares `io_uring_prep_write` for `sizeof(T)` bytes and binds `addr` as `data64`.
  - `static SLAB_FORCE_INLINE void sync_pulse(io_uring_sqe* sqe, int fd) noexcept`: prepares `io_uring_prep_fsync` with sentinel `0xFFFFFFFFFFFFFFFFULL`.
- **Class:** `template<typename EventType, size_t JournalSizeBytes = 1073741824> class alignas(64) io_uring_durable_journal`
  - **Compile-Time Invariant:** `JournalSizeBytes % 512 == 0` (`SECTOR_SIZE = 512`); slot stride is `journal_stream_layout<EventType>::stride`.
  - **Constructor / Destructor:**
    - `explicit io_uring_durable_journal(const char* filepath, int sq_core_id)`: opens `filepath` (`O_CREAT | O_RDWR | O_DIRECT`), pre-truncates to `JournalSizeBytes`, `mmap`s the arena (trying `MAP_HUGETLB | MAP_HUGE_2MB | MAP_LOCKED`, then `MAP_LOCKED`, then unlocked anonymous pages), and initializes a 256-entry `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF` (clamping `sq_core_id`, falling back to `IORING_SETUP_SQPOLL`).
    - `~io_uring_durable_journal() noexcept`: calls `force_flush()`, truncates file to `persistent_horizon_`, unmaps arena, closes `fd_`, and exits `ring_`. (Non-copyable.)
  - **Methods:**
    - `EventType* reserve_slot() noexcept`: advances `write_cursor_` by `STRIDE`; returns `nullptr` if exhausted.
    - `void commit_slot(EventType* slot_ptr) noexcept` / `void commit_slot() noexcept` / `void commit() noexcept`: submits `write_pulse`, wakes SQPOLL only if `IORING_SQ_NEED_WAKEUP` is set, and advances `persistent_horizon_`.
    - `void poll_completions() noexcept`: peeks up to 32 CQEs via `uring_shim::peek_batch_cqe` and advances `completion_pulse_`.
    - `void force_flush()`: drains all pending writes, submits `sync_pulse`, and waits for `fsync` completion via `io_uring_wait_cqe`.
    - `void reset() noexcept`, `uint8_t* get_arena_base() const noexcept`, `uint64_t get_sync_watermark() const noexcept`.

## 3. Integration & Constraints

- **Single-Producer Cursors:** `write_cursor_`, `persistent_horizon_`, `submission_pulse_`, and `completion_pulse_` are `alignas(64)` non-atomic scalars; callers must serialize access to a single producer thread.
- **`O_DIRECT` Alignment:** `JournalSizeBytes` must be a multiple of 512 bytes, and `journal_stream_layout<EventType>::stride` must satisfy filesystem `O_DIRECT` alignment.
- **Related Files:**
  - Header: [`include/slabflux/io/io_uring_durable_journal.hpp`](../../../include/slabflux/io/io_uring_durable_journal.hpp)
  - Foundation: [`foundation_io_uring_durable_journal.md`](foundation_io_uring_durable_journal.md)
