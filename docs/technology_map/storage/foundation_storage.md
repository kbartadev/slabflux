# Foundation: Asynchronous Storage

## 1. Theoretical & Hardware Foundation
Durable event logging in low-latency systems decouples hot-path event production from blocking disk I/O by pre-allocating memory-mapped or `io_uring`-backed journal arenas, writing fixed-stride POD records, and validating contiguous prefixes on crash recovery:

- **Zero-Copy Sink (`durable_sink` / `durable_sink_base`):** Instead of heap-allocating events and serializing them into a file stream, callers reserve slots directly inside the underlying journal arena (`reserve_slot()`) and publish them (`commit()`). Parameterizing `durable_sink` over `JournalType` supports both `mmap`-backed journals and `io_uring` journals with submission-queue core affinity (`sq_core_id`) and optional `force_flush()`.
- **Cache-Line Strided Replay (`durable_source`):** On recovery or replay, a dedicated I/O thread reads fixed-size POD records from the persistent log into pre-allocated core domain memory, pushing them into a target conduit with yield-based backpressure when the core or conduit is full. `durable_source.hpp` aligns traversal strides to 64-byte boundaries (`(sizeof(T) + 63) & ~63`) and uses positional `::pread` on POSIX to avoid file-cursor drift, while `durable_storage.hpp` includes an `O_DIRECT` all-zero block padding guard.
- **Torn-Tail Recovery (`journal_tail_validator`):** Sequential write-ahead logs can end with partial or zeroed frames after an ungraceful shutdown. Scanning from offset `0` for the magic header `k_journal_magic_sf` (`0x4653`, `'SF'`) identifies the exact byte boundary of the last contiguous valid frame so `::ftruncate` can strip any torn tail before replay.

## 2. Grounding in Codebase
- [`include/slabflux/storage/durable_sink.hpp`](../../../include/slabflux/storage/durable_sink.hpp):
  - `durable_sink_base<EventType, JournalSizeBytes = 1073741824>` (`alignas(64)`): Wraps `slabflux::io::durable_journal`, exposing `get_arena_base()`, `reserve_slot()`, `reset()`, `commit()`.
  - `durable_sink<EventType, JournalType, JournalSizeBytes = 1073741824>` (`alignas(64)`): Supports `(filepath, sq_core_id)` and `(filepath)` constructors and SFINAE-guarded `force_flush()`.
- [`include/slabflux/storage/durable_source.hpp`](../../../include/slabflux/storage/durable_source.hpp):
  - `journal_source_synthesis<T>`: Computes 64-byte-aligned `stride`.
  - `durable_source<DomainType, TargetConduit, core::POD Event>`: Reads via `::pread` (POSIX) / `_read` (Windows) into `domain_.template make_uninitialized<Event>()` and pushes into `conduit_.push(...)`.
- [`include/slabflux/storage/durable_storage.hpp`](../../../include/slabflux/storage/durable_storage.hpp):
  - `durable_source<DomainType, TargetConduit, Event>`: Reads via `OS_READ` into `domain_.make()`, skips all-zero `O_DIRECT` padding blocks, and pushes via `conduit_.try_push(ev.get())`.
- [`include/slabflux/storage/journal_tail_validator.hpp`](../../../include/slabflux/storage/journal_tail_validator.hpp):
  - `k_journal_magic_sf = 0x4653`.
  - `valid_journal_prefix_bytes<Frame>(data, file_size)` and `valid_journal_strided_prefix_bytes<Frame, Stride>(data, file_size)`.
  - `truncate_journal_tail<Frame>(path)` (non-Windows): Reads the WAL and calls `::ftruncate(fd, static_cast<off_t>(valid))`.

## 3. References
1. **Axboe, J.** (2019). *Efficient IO with io_uring*. Linux Kernel Archives.
2. **Kreps, J.** (2014). *The Log: What every software engineer should know about real-time data's unifying abstraction*.
