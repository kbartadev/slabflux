# SlabFlux Core: HugePage Allocator ([`hugepage_allocator.hpp`](../../../include/slabflux/core/hugepage_allocator.hpp), [`sys/hugepage_allocator.hpp`](../../../include/slabflux/sys/hugepage_allocator.hpp))

## 1. Architectural Overview
Standard 4 KB OS pages incur demand-paging faults on first touch, frequent TLB misses over large working sets, and silent cross-NUMA or far-memory/CXL placement under memory pressure—introducing microsecond-to-millisecond latency spikes. To eliminate demand-paging jitter and minimize TLB pressure for latency-critical buffers, `slabflux::core::allocate_huge_pinned` and `slabflux::sys::hugepage_allocator<T>` provide physically pinned 2 MB HugePage allocation via direct Linux `::mmap` backed by `MAP_HUGETLB | MAP_LOCKED`. They pair these allocations with NUMA and DRAM locality enforcement (`numa_set_preferred` in `slabflux::core`, or strict `::mbind` + `tier_guard::enforce_dram_locality` in `slabflux::sys`), allowing engineers to back large ring buffers, slab pools, and DMA/zero-copy transfer buffers with pinned physical memory.

## 2. Data Structures, Memory Layout & Alignment
- **Core Function (`slabflux::core::allocate_huge_pinned<T, Capacity>`):**
  - Stateless function template parameterized by element type `T` and compile-time `Capacity`.
  - Computes `size = Capacity * sizeof(T)` and aligns up to 2 MB (`2 * 1024 * 1024` bytes):
    `(size + (2 * 1024 * 1024) - 1) & ~((2 * 1024 * 1024) - 1)`.
- **System Class (`slabflux::sys::hugepage_allocator<T>`):**
  - Stateless class template with `static constexpr size_t HUGEPAGE_SIZE = 2 * 1024 * 1024`.
  - Aligns `count * sizeof(T)` up to `HUGEPAGE_SIZE`.

## 3. Algorithms, Concurrency & Invariants
- **`slabflux::core::allocate_huge_pinned(int numa_node)`:**
  - Calls `::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_LOCKED, -1, 0)`.
  - Calls `handle_critical_error("Hugepage allocation failed")` if `::mmap` returns `MAP_FAILED`.
  - If `numa_node != -1`, calls `numa_set_preferred(numa_node)` after `::mmap` (sets the calling thread's preferred NUMA node; no `munmap` wrapper is provided in this header).
- **`slabflux::sys::hugepage_allocator<T>::allocate(size_t count, int numa_node = -1)`:**
  - Returns `nullptr` immediately if `count == 0` or if `::mmap(..., MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_LOCKED, -1, 0)` returns `MAP_FAILED`.
  - If `numa_node >= 0`, enforces strict NUMA binding via `::mbind(ptr, aligned_size, MPOL_BIND, &nodemask, sizeof(nodemask) * 8, MPOL_MF_STRICT)`. On `mbind` failure, calls `::munmap(ptr, aligned_size)` and `slabflux::core::handle_critical_error(...)`.
  - Calls `tier_guard::enforce_dram_locality(ptr, aligned_size)` to prevent silent spilling to far-memory/CXL tiers.
  - `deallocate(T* ptr, size_t count = 0)` unmaps `aligned_size` bytes via `::munmap` when `ptr != nullptr`.

## 4. Public API & Usage
- **Core (`slabflux::core`):**
  - `template<typename T, size_t Capacity> inline T* allocate_huge_pinned(int numa_node)`
- **Sys (`slabflux::sys`):**
  - `template<typename T> class hugepage_allocator`:
    - `T* allocate(size_t count, int numa_node = -1)`
    - `void deallocate(T* ptr, size_t count = 0)`

## 5. Linked Headers & Related Docs
- [`include/slabflux/core/hugepage_allocator.hpp`](../../../include/slabflux/core/hugepage_allocator.hpp)
- [`include/slabflux/sys/hugepage_allocator.hpp`](../../../include/slabflux/sys/hugepage_allocator.hpp)
- [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`include/slabflux/sys/tier_guard.hpp`](../../../include/slabflux/sys/tier_guard.hpp)
- Related: [Slab Allocator](huge_slab_pool.md)
