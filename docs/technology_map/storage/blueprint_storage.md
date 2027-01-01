# Blueprint: Asynchronous Storage

## 1. Architectural Role
Provides the durable write-ahead sink, deterministic log replay source, and torn-tail WAL validator for `slabflux::storage`. Write-path components delegate zero-copy slot reservation and persistence to an underlying journal (`slabflux::io::durable_journal` or a custom `JournalType` such as `io_uring`), while recovery and replay components validate contiguous frame prefixes and stream persisted events back into a `DomainType` and `TargetConduit` on a dedicated I/O thread.

## 2. Core Components & API Quick-Reference

### `durable_sink_base` & `durable_sink`
**Header:** [`durable_sink.hpp`](../../../include/slabflux/storage/durable_sink.hpp)

- `template <typename EventType, size_t JournalSizeBytes = 1073741824> class alignas(64) durable_sink_base`:
  - Wraps `slabflux::io::durable_journal<EventType, JournalSizeBytes>`.
  - `explicit durable_sink_base(const char* filepath) noexcept`
  - `[[nodiscard]] uint8_t* get_arena_base() const noexcept`
  - `[[nodiscard]] EventType* reserve_slot() noexcept`: Zero-copy slot allocation from the journal arena.
  - `SLAB_FORCE_INLINE void reset() noexcept`: Out-of-band arena pointer reset.
  - `void commit() noexcept`: Calls `journal_.commit_slot()`.
- `template <typename EventType, typename JournalType, size_t JournalSizeBytes = 1073741824> class alignas(64) durable_sink`:
  - Parameterized over `JournalType` with constructors `(const char* filepath, int sq_core_id)` (for `io_uring` SQ_AFF) and `(const char* filepath)`.
  - Exposes `get_arena_base()`, `reserve_slot()`, `reset()`, `commit()`, and conditionally `force_flush()` when `JournalType::force_flush()` is well-formed.

### `durable_source` (Strided Replay) & `journal_source_synthesis`
**Header:** [`durable_source.hpp`](../../../include/slabflux/storage/durable_source.hpp)

- `template <typename T> struct journal_source_synthesis`: Computes 64-byte aligned physical stride `stride = (sizeof(T) + 63) & ~std::size_t(63)`.
- `template <typename DomainType, typename TargetConduit, core::POD Event> class durable_source`:
  - Enforces `journal_source_synthesis<Event>::stride >= sizeof(Event)`.
  - `durable_source(DomainType& domain, TargetConduit& conduit, const char* filepath)`: Opens `filepath` read-only (`O_RDONLY`).
  - `void run_replay() noexcept`: Allocates slots via `domain_.template make_uninitialized<Event>()`, reads `sizeof(Event)` bytes via `::pread` at `current_offset` (or `OS_READ` on Windows), pushes into `conduit_.push(std::move(ev))` with `std::this_thread::yield()` backpressure, and advances `current_offset += STRIDE`.
  - `void stop() noexcept`

### `durable_source` (Zero-Padding Guard Variant)
**Header:** [`durable_storage.hpp`](../../../include/slabflux/storage/durable_storage.hpp)

- `template <typename DomainType, typename TargetConduit, typename Event> class durable_source`:
  - Alternative replay reader using `domain_.make()`, sequential `OS_READ`, an all-zero 64-bit word scan to skip `O_DIRECT` zero-padded blocks, and `conduit_.try_push(ev.get())` with `ev.release()`.

### Journal Tail Validation
**Header:** [`journal_tail_validator.hpp`](../../../include/slabflux/storage/journal_tail_validator.hpp)

- `static constexpr uint16_t k_journal_magic_sf = 0x4653;` (`'SF'`)
- `template<typename Frame> [[nodiscard]] size_t valid_journal_prefix_bytes(const uint8_t* data, size_t file_size) noexcept`: Requires `sizeof(Frame) > 4`; scans contiguous `Frame` records and returns the byte offset before the first magic mismatch or incomplete trailing record.
- `template<typename Frame, size_t Stride> [[nodiscard]] size_t valid_journal_strided_prefix_bytes(const uint8_t* data, size_t file_size) noexcept`: Same prefix check at fixed `Stride >= sizeof(Frame)` (e.g., 512-byte sectors).
- `template<typename Frame> [[nodiscard]] size_t truncate_journal_tail(const char* path) noexcept` (POSIX only): Reads `path`, computes `valid_journal_prefix_bytes<Frame>`, and calls `::ftruncate` to the last valid frame boundary (returns `0` on I/O failure).

## 3. Integration & Constraints
- **Header Inclusion Conflict**: Both `durable_source.hpp` and `durable_storage.hpp` define `slabflux::storage::durable_source`; do not include both in the same translation unit.
- **Alignment & Threading**: `durable_sink_base` and `durable_sink` are `alignas(64)`. `durable_source::run_replay()` is a blocking loop intended for a dedicated I/O thread, yielding on pool exhaustion or conduit backpressure.
- **Frame Layout**: `journal_tail_validator` functions assume `Frame` stores the 2-byte magic `k_journal_magic_sf` (`0x4653`) at byte offset `0`.
- **Headers & Sibling Docs**:
  - Headers: [`durable_sink.hpp`](../../../include/slabflux/storage/durable_sink.hpp), [`durable_source.hpp`](../../../include/slabflux/storage/durable_source.hpp), [`durable_storage.hpp`](../../../include/slabflux/storage/durable_storage.hpp), [`journal_tail_validator.hpp`](../../../include/slabflux/storage/journal_tail_validator.hpp)
  - Sibling Docs: [Storage Index](storage.index.md), [Storage Foundation](foundation_storage.md), [Durable Sink](durable_sink.md), [Durable Source](durable_source.md), [Durable Storage](durable_storage.md), [Journal Tail Validator](journal_tail_validator.md)
