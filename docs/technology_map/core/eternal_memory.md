# SlabFlux Core: Eternal Memory ([`eternal_memory.hpp`](../../../include/slabflux/core/eternal_memory.hpp))

## 1. Architectural Overview
Standard `memcpy` and normal CPU stores only update volatile CPU caches (L1/L2/L3), leaving data vulnerable to loss on power failure or crash in persistent-memory buffers, while `clflush` unnecessarily evicts lines from cache and `msync` system calls incur kernel transition overhead. Within the `slabflux::core` namespace, `persist_block` provides a physical write-through cache persistence primitive as an inline, header-only utility. By issuing x86-64 cache-line write-back (`_mm_clwb`) intrinsics at 64-byte strides followed by a store fence (`_mm_sfence`), it flushes a contiguous virtual memory range out of the CPU cache hierarchy toward the persistence domain (such as non-volatile memory or persistent storage buffers) and enforces store ordering without OS syscalls or dynamic allocation, making it suited for persistence-critical paths where stores to mapped or non-volatile memory must be durably ordered.

## 2. Data Structures, Memory Layout & Alignment
- This header defines no classes or structs; it operates directly on caller-supplied memory ranges `[addr, addr + len)` at 64-byte cache-line granularity (`i += 64`).

## 3. Algorithms, Concurrency & Invariants
- **Cache-Line Write-Back Loop:** Iterates byte offset `i` from `0` while `i < len` in steps of `64`, issuing `_mm_clwb(const_cast<char*>(p + i))` for each cache line. Unlike `clflush`, `clwb` writes dirty cache lines back to memory without necessarily invalidating them from the CPU cache.
- **Store Fence:** Executes `_mm_sfence()` after the loop completes so that all preceding stores and `_mm_clwb` write-backs are globally ordered before subsequent stores or persistence markers.
- **Edge Cases & Alignment:**
  - If `len == 0`, the loop executes zero iterations and only `_mm_sfence()` is issued.
  - Because the loop increments by `64` starting at `addr`, if `addr` is not 64-byte aligned or `len` is not a multiple of `64`, the tail bytes near `addr + len` may reside in an additional cache line not directly addressed by `p + i` when `(addr % 64) + (len % 64) > 64`. Callers requiring full-range flushing on unaligned buffers should align `addr` down and `len` up to 64-byte boundaries.

## 4. Public API & Usage
- `inline void persist_block(const void* addr, size_t len) noexcept` — Flushes `[addr, addr + len)` using `_mm_clwb` at 64-byte strides followed by `_mm_sfence()`.

```cpp
slabflux::core::persist_block(record_ptr, sizeof(Record));
```

## 5. Linked Headers & Related Docs
- [`include/slabflux/core/eternal_memory.hpp`](../../../include/slabflux/core/eternal_memory.hpp)
- Related: [Hardware Barrier](hardware_barrier.md)
