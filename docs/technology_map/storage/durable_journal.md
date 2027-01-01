# Foundation: Durable Journal ([`slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Traditional Write-Ahead Logs that issue per-event `write()` syscalls, serialize variable-length records into intermediate buffers, or dynamically extend files incur syscall overhead, kernel-stack copies, and filesystem block-allocation jitter on the hot path. Sharing a single cache line across reservation and publication cursors also causes false sharing.
- **What It Is For & Where It Fits:** `durable_journal.hpp` (`slabflux::io`) provides a zero-copy, append-only WAL backed by a pre-truncated, `MAP_SHARED | MAP_POPULATE` memory-mapped file where `core::POD` events are written directly into 512-byte sector-aligned slots (`journal_stream_layout<EventType>::stride`). It exposes `reserve_slot()` and `commit_slot()`/`commit()` using cache-line-isolated `write_cursor_` and `persistent_horizon_` atomics, serving as the underlying persistence engine for `durable_sink_base` and `durable_sink`.

## 1. Architectural Overview
Namespace: `slabflux::io`

`durable_journal` provides an ultra-low-latency, zero-copy, append-only Write-Ahead Log (WAL) backed by a pre-allocated, memory-mapped file (`mmap` with `MAP_SHARED | MAP_POPULATE`). It serves as the persistence anchor that records POD events directly into mapped memory without per-event serialization loops or `write()` system calls on the reservation/commit path.

- **Role in SlabFlux**: Persists fixed-stride `core::POD` events sequentially into a pre-sized journal file (`JournalSizeBytes`, default 1 GiB) with sector-aligned physical strides.
- **Execution & Memory Model**: Pre-truncates the backing file to `JournalSizeBytes` and maps it with `MAP_SHARED | MAP_POPULATE` at construction time to eliminate hot-path page faults. Each event slot is aligned to a 512-byte sector boundary (`journal_stream_layout<EventType>::stride`).
- **Concurrency Model**: Uses two cache-line-isolated atomic watermarks (`write_cursor_` and `persistent_horizon_`) for lock-free slot reservation and horizon publication.

## 2. Data Structures, Memory Layout & Alignment
- `template <typename T> struct journal_stream_layout`:
  - `static constexpr std::size_t stride = (sizeof(T) + 511) & ~std::size_t(511)` — rounds `sizeof(T)` up to the nearest 512-byte sector multiple.
- `template<core::POD EventType, size_t JournalSizeBytes = 1073741824> class alignas(64) durable_journal`:
  - Compile-time invariant: `static_assert(journal_stream_layout<EventType>::stride >= sizeof(EventType), "Structural Breach: Stride underflow")`.
  - `int fd_{-1}` — POSIX file descriptor for the journal file.
  - `alignas(64) std::atomic<uint64_t> write_cursor_{0}` — byte offset of the next unreserved slot, isolated on its own 64-byte cache line.
  - `alignas(64) std::atomic<uint64_t> persistent_horizon_{0}` — byte offset of the committed/published horizon, isolated on its own 64-byte cache line.
  - `uint8_t* base_ptr_{nullptr}` — base address of the `mmap` arena.
  - `static constexpr size_t STRIDE = journal_stream_layout<EventType>::stride` — cached slot stride in bytes.

## 3. Algorithms, Concurrency & Invariants
- **Initialization (`durable_journal(filepath)`)**:
  - Opens `filepath` with `::open(filepath, O_CREAT | O_RDWR, 0666)`. If `fd_ == -1`, returns leaving `base_ptr_ = nullptr`.
  - Calls `::ftruncate(fd_, JournalSizeBytes)` to pre-allocate blocks, then maps `JournalSizeBytes` with `::mmap(nullptr, JournalSizeBytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE, fd_, 0)`.
- **Zero-Copy Reservation (`reserve_slot`)**:
  - Atomically advances `write_cursor_` by `STRIDE` using `std::memory_order_relaxed`.
  - If `offset >= JournalSizeBytes` (hinted unlikely via `__builtin_expect`), returns `nullptr`.
  - Returns `reinterpret_cast<EventType*>(base_ptr_ + offset)`.
- **Horizon Advancement (`commit_slot` / `commit`)**:
  - Advances `persistent_horizon_` by `STRIDE` using `std::memory_order_release`, acting as the publication barrier so writes to the slot become visible to readers observing `get_sync_watermark()` (`std::memory_order_acquire`).
- **Durability & Shutdown (`force_flush`, `~durable_journal`)**:
  - `force_flush()` loads `horizon = persistent_horizon_.load(std::memory_order_acquire)`; if `horizon > 0`, calls `::msync(base_ptr_, (horizon + 4095) & ~4095UL, MS_SYNC)` (page-aligned up to 4 KiB).
  - `~durable_journal()` performs the same horizon-aware `::msync(..., MS_SYNC)` if `horizon > 0`, truncates the file via `::ftruncate(fd_, persistent_horizon_.load(std::memory_order_relaxed))` to trim unused pre-allocated blocks, unmaps `base_ptr_`, and closes `fd_`.
- **Reset (`reset`)**:
  - Stores `0` into both `write_cursor_` and `persistent_horizon_` with `std::memory_order_relaxed`.

## 4. Public API & Signatures
```cpp
namespace slabflux::io {

template <typename T>
struct journal_stream_layout {
    static constexpr std::size_t stride = (sizeof(T) + 511) & ~std::size_t(511);
};

template<core::POD EventType, size_t JournalSizeBytes = 1073741824>
class alignas(64) durable_journal {
public:
    explicit durable_journal(const char* filepath) noexcept;
    ~durable_journal() noexcept;

    SLAB_FORCE_INLINE void force_flush() noexcept;
    [[nodiscard]] inline uint8_t* get_arena_base() const noexcept;
    [[nodiscard]] SLAB_FORCE_INLINE EventType* reserve_slot() noexcept;
    SLAB_FORCE_INLINE void commit_slot() noexcept;
    SLAB_FORCE_INLINE void commit() noexcept;
    SLAB_FORCE_INLINE void commit_slot(EventType*) noexcept;
    [[nodiscard]] SLAB_FORCE_INLINE uint64_t get_sync_watermark() const noexcept;
    SLAB_FORCE_INLINE void reset() noexcept;
};

} // namespace slabflux::io
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
