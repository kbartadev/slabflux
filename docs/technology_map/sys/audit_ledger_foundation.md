# Foundation: Audit Ledger ([`slabflux/sys/audit_ledger.hpp`](../../../include/slabflux/sys/audit_ledger.hpp))

## 1. Theoretical & Hardware Foundation
The `audit_ledger` subsystem provides an append-only, zero-copy diagnostic and write-ahead logging (WAL) facility designed for deterministic fault tracking without invoking standard library loggers or kernel write syscalls on the critical path:

- **Cache-Line-Aligned Fixed Records**: `audit_entry` is aligned to `slabflux::core::CACHE_LINE_SIZE` (64 bytes) and totals 128 bytes (`lsn`, `error_code`, `health_signature`, and a 104-byte `message` buffer), spanning exactly two 64-byte cache lines. This prevents write-tearing and false sharing across record boundaries.
- **Append-Only Persistent Memory Commits**: `ledger_append_allocator<T>` enforces type-level sequential appends via a relaxed atomic fetch-and-add (`head_ref.fetch_add(1, std::memory_order_relaxed)`). Durability and global visibility are decoupled into `commit_to_pmem(T* ptr)`, which issues `_mm_clwb` (Cache Line Write Back) across every 64-byte cache line covering `sizeof(T)` followed by `_mm_sfence()` to order persistence before subsequent operations.
- **Zero-Copy Memory-Mapped Traversal & AVX-512 Gather**: `audit_ledger<EntryType>` maps the backing file read-only into the process address space using `::mmap(..., PROT_READ, MAP_SHARED, fd_, 0)`. When `sizeof(EntryType) % 8 == 0`, `next(uint64_t target_lsn)` scans 8 entries per iteration using AVX-512 hardware gather (`_mm512_i64gather_epi64` with scale `8` and stride `sizeof(EntryType) / 8`), compares all 8 LSNs in parallel against `_mm512_set1_epi64(target_lsn)` via `_mm512_cmpge_epu64_mask`, and locates the first match in $O(1)$ bit-scan time using `std::countr_zero(mask)`. Remaining tail entries (< 8) fall back to a sequential scan.

## 2. Grounding in Codebase
- [`include/slabflux/sys/audit_ledger.hpp`](../../../include/slabflux/sys/audit_ledger.hpp):
  - `concept LedgerEntry`: Requires `std::is_trivially_copyable_v<T>` and `e.lsn` convertible to `uint64_t`.
  - `struct alignas(slabflux::core::CACHE_LINE_SIZE) audit_entry`: 128-byte record (`uint64_t lsn`, `uint64_t error_code`, `uint64_t health_signature`, `char message[104]`).
  - `template <LedgerEntry T> class ledger_append_allocator`: Provides `make_raw()` (constrained by `core::POD<T>`) and `commit_to_pmem(T* ptr)` (`_mm_clwb` + `_mm_sfence`).
  - `template <LedgerEntry EntryType = slabflux::sys::audit_entry> class audit_ledger`: Memory-maps the ledger file (`::open`, `::fstat`, `::mmap` with `PROT_READ` and `MAP_SHARED`) and implements `next(uint64_t target_lsn)` and `is_valid()`.

## 3. References
1. **Intel Corporation**. *Intel Architecture Instruction Set Extensions Programming Reference*. (`CLWB`, `SFENCE`, `VPGATHERQQ`, and `TZCNT` semantics).
2. **Scargall, C.** (2020). *Programming Persistent Memory*. Apress. (DAX memory-mapped persistence and cache-line writeback patterns).
3. **McKenney, P. E.** (2017). *Is Parallel Programming Hard, And, If So, What Can You Do About It?* (Cache-line alignment and false-sharing mitigation).
