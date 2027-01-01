# SlabFlux Core: Durable Journal ([`durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp))

## 1. Architectural Overview
Standard `write()`/`fsync()` append paths and buffered `std::ofstream` logging incur frequent system-call overhead, kernel page-cache copies, and unpredictable I/O stalls on the hot path, while unaligned record sizes can cause read-modify-write amplification on block storage. `slabflux::io::durable_journal` addresses this as an append-only, memory-mapped persistent journal in the `slabflux::io` namespace. It maps a pre-allocated backing file into virtual memory via POSIX `mmap(MAP_SHARED | MAP_POPULATE)` with 512-byte sector-aligned slot strides (`journal_stream_layout`), allowing producers to reserve slots directly in user space (`reserve_slot()`) and commit them by advancing an atomic persistence horizon (`commit_slot()`), with deterministic `msync(MS_SYNC)` flushing on demand or destruction. Storage, runtime, cluster, and recovery subsystems—including `durable_sink`, `rte::environment`, `cluster_orchestrator`, `replay_manager`, `durable_saga_orchestrator`, `authoritative_bridge`, and `nexus_connector`—rely on it whenever POD events must be persisted with minimal hot-path latency.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename T> struct journal_stream_layout`**:
  - `static constexpr std::size_t stride = (sizeof(T) + 511) & ~std::size_t(511);`
  - Rounds `sizeof(T)` up to a multiple of 512 bytes (`SECTOR_SIZE`) for sector-aligned `O_DIRECT`-compatible layout.
- **`template <core::POD EventType, size_t JournalSizeBytes = 1073741824> class alignas(64) durable_journal`**:
  - `static_assert(journal_stream_layout<EventType>::stride >= sizeof(EventType), "Structural Breach: Stride underflow");`
  - `int fd_{-1}`: File descriptor opened with `O_CREAT | O_RDWR` (`0666`).
  - `alignas(64) std::atomic<uint64_t> write_cursor_{0}`: Byte offset for slot reservation, cache-line isolated.
  - `alignas(64) std::atomic<uint64_t> persistent_horizon_{0}`: Committed byte horizon, cache-line isolated.
  - `uint8_t* base_ptr_{nullptr}`: Base pointer of the `mmap` region (`MAP_SHARED | MAP_POPULATE`).
  - `static constexpr size_t STRIDE = journal_stream_layout<EventType>::stride`: Fixed byte stride per slot.

## 3. Algorithms, Concurrency & Invariants
- **Initialization & Pre-allocation**: The constructor opens `filepath`, pre-allocates `JournalSizeBytes` (default 1 GiB) via `::ftruncate`, and maps the file with `PROT_READ | PROT_WRITE` and `MAP_SHARED | MAP_POPULATE` to fault pages in upfront. If `::open` or `::mmap` fails, `fd_` remains `-1` or `base_ptr_` remains `nullptr` (`noexcept`).
- **Two-Phase Reservation & Commit**:
  - `reserve_slot()` atomically increments `write_cursor_` by `STRIDE` using `std::memory_order_relaxed` (deferring the publishing barrier to commit). If `offset >= JournalSizeBytes` (`[[unlikely]]`), it returns `nullptr`. Otherwise it returns `reinterpret_cast<EventType*>(base_ptr_ + offset)`.
  - `commit_slot()` advances `persistent_horizon_` by `STRIDE` using `std::memory_order_release`, acting as the publishing barrier so payload writes are visible before the reader horizon advances.
  - `get_sync_watermark()` loads `persistent_horizon_` with `std::memory_order_acquire`.
- **Horizon-Aware Flush & Teardown**:
  - `force_flush()` loads `persistent_horizon_` with `std::memory_order_acquire` and, if `horizon > 0`, calls `::msync(base_ptr_, (horizon + 4095) & ~4095UL, MS_SYNC)` (page-aligned to 4096 bytes).
  - The destructor performs the same horizon-aware `::msync`, truncates the file via `::ftruncate` to `persistent_horizon_.load(std::memory_order_relaxed)` so unused pre-allocated blocks are stripped, unmaps `base_ptr_`, and closes `fd_`.

## 4. Public API & Signatures
- `explicit durable_journal(const char* filepath) noexcept`
- `~durable_journal() noexcept`
- `SLAB_FORCE_INLINE void force_flush() noexcept`
- `[[nodiscard]] inline uint8_t* get_arena_base() const noexcept`
- `[[nodiscard]] SLAB_FORCE_INLINE EventType* reserve_slot() noexcept`
- `SLAB_FORCE_INLINE void commit_slot() noexcept`
- `SLAB_FORCE_INLINE void commit() noexcept` — Legacy alias for `commit_slot()`.
- `SLAB_FORCE_INLINE void commit_slot(EventType*) noexcept` — Pointer-based overload forwarding to `commit_slot()`.
- `[[nodiscard]] SLAB_FORCE_INLINE uint64_t get_sync_watermark() const noexcept`
- `SLAB_FORCE_INLINE void reset() noexcept` — Resets `write_cursor_` and `persistent_horizon_` to `0` (`std::memory_order_relaxed`).

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
