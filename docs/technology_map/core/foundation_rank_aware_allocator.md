# Foundation: Rank-Aware Allocator

**Header:** [`include/slabflux/core/rank_aware_allocator.hpp`](../../../include/slabflux/core/rank_aware_allocator.hpp)

## 1. Theoretical & Hardware Foundation

Modern DRAM controllers organize physical memory into channels, DIMMs, ranks, and banks. When independent hot buffers happen to map to different rows within the same DRAM bank or rank, alternating accesses trigger row-buffer conflicts (precharge + activate latency penalties) and controller-level serialization. Spacing consecutive buffer allocations apart by a large power-of-two physical stride (e.g., 256 MiB) within a HugePage-backed region distributes buffers across distinct DRAM banks and ranks, reducing bank-conflict stalls.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/rank_aware_allocator.hpp`](../../../include/slabflux/core/rank_aware_allocator.hpp)
- **Namespace:** `slabflux::core`
- **Verified Symbols & Invariants:**
  - `extern "C" void* get_hugepage_base();` — External base-address provider for the HugePage region.
  - `class rank_aware_allocator`:
    - `static void* allocate_isolated_buffer(size_t size)` — Computes `static_cast<char*>(get_hugepage_base()) + current_offset` using a `static uintptr_t current_offset = 0`, then advances `current_offset` by a fixed 256 MiB stride (`1024 * 1024 * 256` bytes).

## 3. References

1. Intel Corporation. *Intel® 64 and IA-32 Architectures Software Developer's Manual*, System Programming Guide (Memory Ranks and Channels).
