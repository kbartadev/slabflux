# Blueprint: mirrored_journal.hpp

**Header:** [`include/slabflux/io/mirrored_journal.hpp`](../../../include/slabflux/io/mirrored_journal.hpp)

## 1. Architectural Role

`mirrored_journal` provides user-space RAID-1 style physical redundancy by multiplexing asynchronous `O_DIRECT | O_DSYNC` writes across two independent `io_uring` SQPOLL rings targeting two separate storage paths/devices.

## 2. Core Components & API Quick-Reference

- **Namespace:** `slabflux::io`
- **Class:** `template<typename T> class alignas(64) mirrored_journal`
  - **Constant:** `static constexpr std::size_t MAX_BURST_SIZE = 32;`
  - **Constructor:** `mirrored_journal(const char* p1, const char* p2, int primary_cpu, int secondary_cpu) noexcept`
    - Opens `p1` and `p2` with `O_CREAT | O_WRONLY | O_DIRECT | O_DSYNC` (mode `0644`).
    - Initializes two independent 128-entry `io_uring` instances (`ring_primary_`, `ring_secondary_`) with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`, pinned to `primary_cpu` and `secondary_cpu` respectively.
  - **Destructor:** `~mirrored_journal() noexcept` — exits both `io_uring` rings and closes both file descriptors.
  - **Methods:**
    - `inline void persist_event(const void* data, size_t len) noexcept`: obtains an SQE from both rings via `uring_shim::get_sqe`, prepares `io_uring_prep_write` at `file_offset_` for both FDs, checks `IORING_SQ_NEED_WAKEUP` independently per ring (avoiding unnecessary syscalls on the other ring), and advances `file_offset_ += len`.
    - `inline void poll_completions() noexcept`: reaps CQEs from both rings by loading `cq.ktail` (`io_uring_smp_load_acquire`) and advancing `cq.khead` (`io_uring_smp_store_release`).

## 3. Integration & Constraints

- **`O_DIRECT` Requirements:** `data`, `len`, and `file_offset_` must satisfy the underlying block devices' `O_DIRECT` alignment and sector-size requirements.
- **Ring Saturation:** `poll_completions()` must be called periodically to advance both CQ heads and prevent completion ring saturation.
- **Independent Wakeup:** Only rings reporting `IORING_SQ_NEED_WAKEUP` receive `uring_shim::submit`, isolating slow-drive wakeup syscalls from the fast drive.
- **Related Files:**
  - Header: [`include/slabflux/io/mirrored_journal.hpp`](../../../include/slabflux/io/mirrored_journal.hpp)
  - Foundation: [`foundation_mirrored_journal.md`](foundation_mirrored_journal.md)
