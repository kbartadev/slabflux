# Foundation: durable_journal.hpp

**Header:** [`include/slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)

## 1. Theoretical & Hardware Foundation

`durable_journal.hpp` implements a memory-mapped, append-only persistent event journal designed for deterministic latency:

- **Pre-Allocated, Pre-Faulted `mmap` Arena**: The constructor opens the backing file (`O_CREAT | O_RDWR`), pre-allocates `JournalSizeBytes` via `::ftruncate`, and maps it with `::mmap(..., PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, fd_, 0)`. Using `MAP_POPULATE` pre-faults page-table entries up front so hot-path writes do not trigger minor page faults.
- **Sector-Aligned Stride & Page-Aligned Sync**: `journal_stream_layout<T>` rounds `sizeof(T)` up to a 512-byte sector boundary (`(sizeof(T) + 511) & ~std::size_t(511)`). `force_flush()` and `~durable_journal()` call `::msync(base_ptr_, (horizon + 4095) & ~4095UL, MS_SYNC)` only up to the committed `persistent_horizon_`, avoiding unnecessary flushing of unused pre-allocated blocks. On destruction, `::ftruncate` trims the file to `persistent_horizon_`.
- **Two-Phase Atomic Reservation & Release**:
  - `reserve_slot()` advances `write_cursor_` with `fetch_add(STRIDE, std::memory_order_relaxed)` and returns a direct pointer into the mapped arena (`nullptr` if `offset >= JournalSizeBytes`).
  - `commit_slot()` advances `persistent_horizon_` with `fetch_add(STRIDE, std::memory_order_release)`, publishing written payloads to readers querying `get_sync_watermark()` via `std::memory_order_acquire`.
- **Cache-Line Isolation**: `write_cursor_` and `persistent_horizon_` are each `alignas(64)` to prevent false sharing.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
- **Dependencies:** `../core/hot_path_alignment.hpp`, `<atomic>`, `<fcntl.h>`, `<unistd.h>`, `<sys/mman.h>`
- **Verified Symbols:**
  - `slabflux::io::journal_stream_layout<T>`: defines `static constexpr std::size_t stride`.
  - `slabflux::io::durable_journal<core::POD EventType, size_t JournalSizeBytes = 1073741824>` (`alignas(64)`):
    - `reserve_slot()`, `commit_slot()`, `commit()`, `commit_slot(EventType*)`, `force_flush()`, `get_arena_base()`, `get_sync_watermark()`, `reset()`.

## 3. References

1. Axboe, Jens. "Efficient IO with io_uring", Oracle, 2019.
2. Kleppmann, Martin. "Designing Data-Intensive Applications", O'Reilly Media, 2017.
