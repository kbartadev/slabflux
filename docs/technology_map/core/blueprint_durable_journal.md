# Blueprint: durable_journal.hpp

**Header:** [`include/slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)

## 1. Architectural Role
`durable_journal.hpp` provides an append-only, memory-mapped persistence stream in `namespace slabflux::io`. It pre-allocates and `mmap`s a fixed-size backing file so hot-path writers can reserve sector-aligned event slots directly in memory without per-write system calls, flushing committed ranges via `::msync`.

## 2. Core Components & API Quick-Reference
All symbols live in `namespace slabflux::io`:

- **`journal_stream_layout<T>`**:
  - `static constexpr std::size_t stride = (sizeof(T) + 511) & ~std::size_t(511);` — Rounds `sizeof(T)` up to a 512-byte sector boundary.
- **`durable_journal<core::POD EventType, size_t JournalSizeBytes = 1073741824>`** (`alignas(64)`):
  - `explicit durable_journal(const char* filepath) noexcept` — Opens `filepath` (`O_CREAT | O_RDWR`, `0666`), calls `::ftruncate(fd_, JournalSizeBytes)`, and maps it with `::mmap(nullptr, JournalSizeBytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, fd_, 0)`.
  - `~durable_journal() noexcept` — If `persistent_horizon_ > 0`, calls `::msync` on `(horizon + 4095) & ~4095UL` with `MS_SYNC`, truncates the file to `persistent_horizon_`, then calls `::munmap` and `::close`.
  - `[[nodiscard]] SLAB_FORCE_INLINE EventType* reserve_slot() noexcept` — Atomically advances `write_cursor_` by `STRIDE` (`memory_order_relaxed`); returns `nullptr` if `offset >= JournalSizeBytes`, otherwise `reinterpret_cast<EventType*>(base_ptr_ + offset)`.
  - `SLAB_FORCE_INLINE void commit_slot() noexcept` / `commit() noexcept` / `commit_slot(EventType*) noexcept` — Advances `persistent_horizon_` by `STRIDE` with `memory_order_release`.
  - `SLAB_FORCE_INLINE void force_flush() noexcept` — Calls `::msync(..., MS_SYNC)` up to the page-aligned `persistent_horizon_`.
  - `[[nodiscard]] SLAB_FORCE_INLINE uint64_t get_sync_watermark() const noexcept` — Loads `persistent_horizon_` with `memory_order_acquire`.
  - `[[nodiscard]] inline uint8_t* get_arena_base() const noexcept` — Returns `base_ptr_`.
  - `SLAB_FORCE_INLINE void reset() noexcept` — Resets `write_cursor_` and `persistent_horizon_` to `0`.

## 3. Integration & Constraints
- **POD Requirement**: `EventType` is constrained by the `core::POD` concept, and `stride >= sizeof(EventType)` is checked by `static_assert`.
- **Cache-Line Isolation**: `write_cursor_` and `persistent_horizon_` are each `alignas(64)` to prevent false sharing.
- **POSIX Backing**: Uses POSIX `open`/`ftruncate`/`mmap`/`msync`/`munmap`/`close` (`MAP_SHARED | MAP_POPULATE`).
- **Header & Sibling Docs**:
  - [`include/slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
  - Sibling docs: [durable_journal.md](durable_journal.md), [foundation_durable_journal.md](foundation_durable_journal.md)
