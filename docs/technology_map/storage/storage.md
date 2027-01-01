# Foundation: Storage & Durable Journaling

## Background & Purpose
- **Why It Exists (The Problem):** Standard buffered file I/O (`std::ofstream`, `write()`, or unaligned `fwrite()`) incurs per-event kernel syscalls, page-cache copies, heap allocations, and lock contention that break deterministic hot-path latency. Furthermore, sharing cache lines between write and persistence cursors causes false sharing across threads, while unclean shutdowns leave torn trailing records in WAL files.
- **What It Is For & Where It Fits:** This document is the architectural overview of SlabFlux's `slabflux::storage` and `slabflux::io` persistence layer (`durable_journal`, `durable_sink`, `durable_source`, `durable_storage`, and `journal_tail_validator`). It connects hot-path event producers to pre-allocated, sector-aligned, memory-mapped or `io_uring`-backed WAL arenas, drives startup replay into core conduits, and validates or truncates torn journal tails during crash recovery.

## 1. Architectural Overview
The `slabflux::storage` and `slabflux::io` layers provide zero-copy persistent write-ahead logging (WAL), sequential/strided replay into core conduits, and crash-recovery tail validation. Hot-path writes reserve pre-allocated slots directly from a memory-mapped journal file without heap allocation or per-event system calls, while replay and tail-truncation utilities run on dedicated I/O threads or during startup recovery.

## 2. Data Structures & Memory Layout
- **Journal Stream Layout (`slabflux/io/durable_journal.hpp`)**:
  - `journal_stream_layout<T>`: Computes `stride = (sizeof(T) + 511) & ~std::size_t(511)` so every record aligns to a 512-byte sector boundary.
  - `durable_journal<EventType, JournalSizeBytes = 1073741824>` (`alignas(64)`):
    - `int fd_{-1}`: Backing file descriptor.
    - `alignas(64) std::atomic<uint64_t> write_cursor_{0}` and `alignas(64) std::atomic<uint64_t> persistent_horizon_{0}`: Separate cache-line-isolated watermarks.
    - `uint8_t* base_ptr_{nullptr}`: `MAP_SHARED | MAP_POPULATE` memory-mapped arena.
- **Durable Sink (`slabflux/storage/durable_sink.hpp`)**:
  - `durable_sink_base<EventType, JournalSizeBytes = 1073741824>` (`alignas(64)`): Wraps `slabflux::io::durable_journal<EventType, JournalSizeBytes>`.
  - `durable_sink<EventType, JournalType, JournalSizeBytes = 1073741824>` (`alignas(64)`): Generic wrapper over any `JournalType` (supporting both `mmap` journals and `io_uring` journals with `sq_core_id`).
- **Durable Source (`slabflux/storage/durable_source.hpp`, `slabflux/storage/durable_storage.hpp`)**:
  - `journal_source_synthesis<T>` (`durable_source.hpp`): Computes 64-byte aligned `stride = (sizeof(T) + 63) & ~std::size_t(63)`.
  - `durable_source<DomainType, TargetConduit, Event>`: Holds `domain_`, `conduit_`, `fd_`, and `is_running_`.
- **Tail Validator (`slabflux/storage/journal_tail_validator.hpp`)**:
  - `k_journal_magic_sf = 0x4653` (`'SF'`): 16-bit frame magic expected at offset `0` of each `Frame`.

## 3. Algorithms & Invariants
- **Zero-Copy Reservation & Horizon Sync (`durable_journal`, `durable_sink`)**:
  - `durable_journal` pre-sizes the backing file via `::ftruncate(fd_, JournalSizeBytes)` and maps it with `MAP_SHARED | MAP_POPULATE` to avoid hot-path page faults.
  - `reserve_slot()` atomically advances `write_cursor_` by `STRIDE` (`std::memory_order_relaxed`) and returns `nullptr` if `offset >= JournalSizeBytes`.
  - `force_flush()` issues `::msync(base_ptr_, (horizon + 4095) & ~4095UL, MS_SYNC)` up to `persistent_horizon_`. On destruction, `durable_journal` flushes up to `persistent_horizon_` and truncates the file to the committed horizon.
- **Durable Replay (`durable_source.hpp` vs. `durable_storage.hpp`)**:
  - In `durable_source.hpp`, `run_replay()` allocates via `domain_.template make_uninitialized<Event>()`, reads `sizeof(Event)` bytes at `current_offset` using `::pread` (POSIX) or `OS_READ` (Windows), pushes into `conduit_.push(std::move(ev))` with `std::this_thread::yield()` backpressure, and advances `current_offset += STRIDE`.
  - In `durable_storage.hpp`, `run_replay()` allocates via `domain_.make()`, reads `sizeof(Event)` via `OS_READ`, skips all-zero `O_DIRECT` padding blocks (checking `sizeof(Event) / 8` 64-bit words), and pushes via `conduit_.try_push(ev.get())` + `ev.release()`.
- **Torn-Tail Recovery (`journal_tail_validator.hpp`)**:
  - `valid_journal_prefix_bytes<Frame>` and `valid_journal_strided_prefix_bytes<Frame, Stride>` scan sequentially from offset `0`, verifying `k_journal_magic_sf` at the start of each frame and stopping at the first mismatch or incomplete trailing record.
  - `truncate_journal_tail<Frame>(path)` (POSIX) reads the file, computes the valid prefix length, and truncates the file with `::ftruncate` to discard torn writes.

## 4. Public API & Usage
- `durable_sink<EventType, JournalType, JournalSizeBytes>`:
  - `reserve_slot()`, `commit()`, `reset()`, `get_arena_base()`, `force_flush()` (when supported by `JournalType`).
- `durable_source<DomainType, TargetConduit, Event>`:
  - `run_replay() noexcept`, `stop() noexcept`.
- `journal_tail_validator.hpp`:
  - `size_t valid_journal_prefix_bytes<Frame>(const uint8_t* data, size_t file_size) noexcept`
  - `size_t valid_journal_strided_prefix_bytes<Frame, Stride>(const uint8_t* data, size_t file_size) noexcept`
  - `size_t truncate_journal_tail<Frame>(const char* path) noexcept` (POSIX)

## 5. Linked Headers & Related Docs
- Headers:
  - [`slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
  - [`slabflux/storage/durable_sink.hpp`](../../../include/slabflux/storage/durable_sink.hpp)
  - [`slabflux/storage/durable_source.hpp`](../../../include/slabflux/storage/durable_source.hpp)
  - [`slabflux/storage/durable_storage.hpp`](../../../include/slabflux/storage/durable_storage.hpp)
  - [`slabflux/storage/journal_tail_validator.hpp`](../../../include/slabflux/storage/journal_tail_validator.hpp)
- Related Docs:
  - [Storage Index](storage.index.md)
  - [Durable Journal](durable_journal.md)
  - [Durable Sink](durable_sink.md)
  - [Durable Source](durable_source.md)
  - [Durable Storage](durable_storage.md)
  - [Journal Tail Validator](journal_tail_validator.md)
