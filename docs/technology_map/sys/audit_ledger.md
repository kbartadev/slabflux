# SlabFlux Sys: Audit Ledger ([`audit_ledger.hpp`](../../../include/slabflux/sys/audit_ledger.hpp))

## Background & Purpose
- **Why It Exists:** Standard file-based logging and state-verification streams rely on buffered `write()`/`read()` syscalls, mutex-protected queues, and scalar linear scans, which introduce kernel-space copies, page-cache lock contention, and unpredictable tail latency when auditing high-frequency LSN state transitions.
- **What It Is For & Where It Fits:** `audit_ledger.hpp` provides an append-only, cache-line-aligned diagnostic ledger with persistent-memory cache-line flushing (`ledger_append_allocator` using `_mm_clwb` and `_mm_sfence`) and read-only `mmap` traversal accelerated by AVX-512 gathers (`audit_ledger::next`). In `rte::environment`, `verify_audit_ledger()` queries `audit_ledger_` during `run_compute()` when `debug_mode_` is active to compare `engine_->compute_health_sum()` against recorded `health_signature` values and trap state divergence. Use it for deterministic post-write persistence and low-overhead LSN-indexed audit verification.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`audit_ledger.hpp` implements an append-only, memory-mapped diagnostic ledger for high-speed fault tracking and zero-copy health verification. It separates write-side append allocation (`ledger_append_allocator`, with direct persistent-memory cache-line flushing) from read-side traversal (`audit_ledger`, with AVX-512 gather-accelerated LSN lookup over `mmap`).

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename T> concept LedgerEntry`**:
  - Requires `std::is_trivially_copyable_v<T>` and that `e.lsn` is convertible to `uint64_t`.
- **`struct alignas(slabflux::core::CACHE_LINE_SIZE) audit_entry`**:
  - Strictly cache-aligned 128-byte layout (2 cache lines, replacing naive 136-byte layouts):
    - `uint64_t lsn` (8 bytes)
    - `uint64_t error_code` (8 bytes)
    - `uint64_t health_signature` (8 bytes)
    - `char message[104]` (104 bytes)
- **`template <LedgerEntry T> class ledger_append_allocator`**:
  - `T* base_ptr`: Base pointer to the mapped ledger array.
  - `std::atomic<uint64_t>& head_ref`: Reference to the monotonic append index.
- **`template <LedgerEntry EntryType = slabflux::sys::audit_entry> class audit_ledger`**:
  - `int fd_{ -1 }`: Read-only file descriptor (`O_RDONLY`).
  - `void* mmap_base_{ nullptr }`: Result of `::mmap(..., PROT_READ, MAP_SHARED, fd_, 0)`.
  - `size_t file_size_{ 0 }`: File size from `::fstat`.
  - `const EntryType* entries_{ nullptr }`: Typed pointer to mapped records.
  - `size_t num_entries_{ 0 }`: `file_size_ / sizeof(EntryType)`.
  - `size_t current_idx_{ 0 }`: Cursor tracking the current scan position.

## 3. Algorithms, Concurrency & Invariants
- **Append-Only Allocation & DAX Persistence (`ledger_append_allocator`)**:
  - `make_raw()` (constrained by `requires core::POD<T>`): Atomically reserves the next slot via `head_ref.fetch_add(1, std::memory_order_relaxed)`. Relaxed ordering is used because visibility and persistence barriers are enforced post-write by `commit_to_pmem`.
  - `commit_to_pmem(T* ptr)`: Computes `cache_lines = (sizeof(T) + 63) / 64`, flushes each 64-byte line with `_mm_clwb(byte_ptr + (i * 64))`, and issues `_mm_sfence()` to guarantee global visibility and physical persistence without kernel syscalls.
- **Memory-Mapped Initialization & Cleanup (`audit_ledger`)**:
  - Constructor opens `path` with `O_RDONLY`, stats the file, and maps it with `PROT_READ | MAP_SHARED` if `file_size_ >= sizeof(EntryType)`. If `open`, `fstat`, or `mmap` fails, `entries_` remains `nullptr` (`is_valid() == false`).
  - Destructor calls `::munmap` (if mapped) and `::close` (if `fd_ >= 0`).
- **AVX-512 SIMD + Scalar Tail Scan (`audit_ledger::next(uint64_t target_lsn)`)**:
  - Returns `nullptr` immediately if `!entries_`.
  - Starts from `i = current_idx_`.
  - **SIMD Path (`if constexpr (sizeof(EntryType) % 8 == 0)`)**:
    - Computes `stride_qwords = sizeof(EntryType) / 8`.
    - Broadcasts `target_lsn` (`_mm512_set1_epi64`) and constructs 8-lane gather indices (`_mm512_set_epi64(7 * stride_qwords, ..., 0)`).
    - Processes 8 records per iteration (`i + 8 <= num_entries_`): gathers 8 `lsn` values via `_mm512_i64gather_epi64(..., 8)` and compares `>=` with `_mm512_cmpge_epu64_mask`.
    - If `mask != 0` (`SL_EXPECT_FALSE`), computes `first_match = std::countr_zero(mask)`, updates `current_idx_ = i + first_match`, and returns `&entries_[current_idx_]`.
  - **Scalar Tail Path**: Scans remaining entries sequentially for `entries_[i].lsn >= target_lsn`; if found, updates `current_idx_ = i` and returns `&entries_[i]`. Otherwise sets `current_idx_ = num_entries_` and returns `nullptr`.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

template <typename T>
concept LedgerEntry = std::is_trivially_copyable_v<T> && requires(T e) {
    { e.lsn } -> std::convertible_to<uint64_t>;
};

struct alignas(slabflux::core::CACHE_LINE_SIZE) audit_entry {
    uint64_t lsn;
    uint64_t error_code;
    uint64_t health_signature;
    char message[104];
};

template <LedgerEntry T>
class ledger_append_allocator {
public:
    T* make_raw() noexcept requires core::POD<T>;
    void commit_to_pmem(T* ptr) noexcept;
};

template <LedgerEntry EntryType = slabflux::sys::audit_entry>
class audit_ledger {
public:
    explicit audit_ledger(const char* path);
    ~audit_ledger();
    [[nodiscard]] const EntryType* next(uint64_t target_lsn) noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
};

} // namespace slabflux::sys
```
- **`ledger_append_allocator::make_raw()`**: Returns the next slot in the append-only ledger using `memory_order_relaxed` (`noexcept`, requires `core::POD<T>`).
- **`ledger_append_allocator::commit_to_pmem(T* ptr)`**: Flushes all cache lines covering `*ptr` via `_mm_clwb` followed by `_mm_sfence()` (`noexcept`).
- **`audit_ledger::audit_ledger(const char* path)`**: Opens and memory-maps the ledger file read-only.
- **`audit_ledger::next(uint64_t target_lsn)`**: Advances `current_idx_` to the first entry with `lsn >= target_lsn` and returns a pointer to it, or `nullptr` if exhausted (`noexcept`).
- **`audit_ledger::is_valid()`**: Returns `true` if the file was successfully mapped (`noexcept`).

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
