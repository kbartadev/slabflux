# SlabFlux SYS: HugePage Allocator ([`slabflux/sys/hugepage_allocator.hpp`](../../../include/slabflux/sys/hugepage_allocator.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Standard C++ heap allocators (`new` / `malloc`) manage 4 KiB virtual pages, suffer from lock contention and arena fragmentation, allow the OS to swap or migrate pages, and exhaust the CPU's Translation Lookaside Buffer (TLB) on large working sets—triggering expensive page-table walks and minor/major page faults on the hot path. Under memory pressure, pages may also silently spill onto remote NUMA nodes or far-memory/CXL tiers.
- **What It Is For & Where It Fits:** `hugepage_allocator<T>` bypasses the standard heap by mapping and pinning 2 MiB hugepages directly via `mmap(2)` (`MAP_HUGETLB | MAP_LOCKED`), optionally enforcing strict physical NUMA residency (`mbind(2)` with `MPOL_MF_STRICT`) and DRAM-only tiering via `tier_guard::enforce_dram_locality`. It is used for large, latency-critical buffers (such as slabs, ring buffers, and zero-copy host/device transfer regions) where deterministic TLB coverage and guaranteed local DRAM residency are required.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`hugepage_allocator<T>` allocates and pins 2 MiB hugepage-backed virtual memory regions directly via `mmap(2)`, bypassing standard heap allocators. When a target NUMA node is specified, it enforces strict physical NUMA residency via `mbind(2)` and DRAM-only tiering via `tier_guard`.

## 2. Dependencies
- System/Standard headers: `<sys/mman.h>`, `<numaif.h>`, `<cstddef>`, `<cstdint>`
- Internal dependencies:
  - [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) (`slabflux::core::handle_critical_error`)
  - [`slabflux/sys/tier_guard.hpp`](../../../include/slabflux/sys/tier_guard.hpp) (`tier_guard::enforce_dram_locality`)

## 3. Public API & Signatures

```cpp
template<typename T>
class hugepage_allocator {
public:
    static constexpr size_t HUGEPAGE_SIZE = 2 * 1024 * 1024; // 2MB Standard

    T* allocate(size_t count, int numa_node = -1);
    void deallocate(T* ptr, size_t count = 0);
};
```

### Constants
- `HUGEPAGE_SIZE`: `2 * 1024 * 1024` (2 MiB).

### `allocate`
```cpp
T* allocate(size_t count, int numa_node = -1)
```
- Allocates space for `count` elements of type `T`, rounded up to the nearest `HUGEPAGE_SIZE` boundary.
- Returns `nullptr` if `count == 0` (`[[unlikely]]`) or if `::mmap` returns `MAP_FAILED`.

### `deallocate`
```cpp
void deallocate(T* ptr, size_t count = 0)
```
- Unmaps the hugepage region at `ptr` via `::munmap(ptr, aligned_size)`. Returns immediately if `ptr == nullptr`.

## 4. Algorithms & Invariants

### Allocation & Alignment
1. Computes `bytes = count * sizeof(T)` and rounds up to a 2 MiB boundary:
   ```cpp
   size_t aligned_size = (bytes + HUGEPAGE_SIZE - 1) & ~(HUGEPAGE_SIZE - 1);
   ```
2. Invokes `::mmap` with `PROT_READ | PROT_WRITE` and flags `MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_LOCKED` (fd `-1`, offset `0`), pinning physical pages in memory.

### Strict NUMA & DRAM Tier Enforcement
When `numa_node >= 0`:
1. Constructs a bitmask `unsigned long nodemask = (1UL << numa_node)` and calls:
   ```cpp
   ::mbind(ptr, aligned_size, MPOL_BIND, &nodemask, sizeof(nodemask) * 8, MPOL_MF_STRICT)
   ```
2. If `::mbind` returns non-zero, unmaps the region (`::munmap(ptr, aligned_size)`) and invokes `slabflux::core::handle_critical_error("Physical NUMA binding violation: Residency required but unavailable.")`.
3. Calls `tier_guard::enforce_dram_locality(ptr, aligned_size)` to prevent silent spilling into far-memory/CXL pools under memory pressure.

### Deallocation Contract
- `deallocate(ptr, count)` recomputes `aligned_size` from `count * sizeof(T)`. Callers must pass the same `count` used during `allocate()`; passing the default `count = 0` results in `aligned_size == 0`.
