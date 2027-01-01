# Foundation: hugepage_allocator.hpp

**Header:** [`include/slabflux/core/hugepage_allocator.hpp`](../../../include/slabflux/core/hugepage_allocator.hpp)

## 1. Theoretical & Hardware Foundation

Standard 4 KiB virtual memory pages increase Translation Lookaside Buffer (TLB) pressure for multi-megabyte ring buffers and arenas, causing TLB shootdowns and page-walk stalls on hot paths. Furthermore, demand-paged allocations can trigger minor page faults or swap-out jitter during execution.

Linux explicit HugePages (`MAP_HUGETLB`, 2 MiB page size) reduce TLB entry consumption by 512x compared to 4 KiB pages. Combining `MAP_HUGETLB` with `MAP_LOCKED` pins physical frames into RAM so they cannot be paged out. Rounding allocation sizes to a 2 MiB boundary ensures full-page alignment, and setting NUMA preferred-node affinity (`numa_set_preferred`) biases physical backing toward the local memory controller to avoid cross-socket latency.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/hugepage_allocator.hpp`](../../../include/slabflux/core/hugepage_allocator.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::core`):**
  - `template<typename T, size_t Capacity> inline T* allocate_huge_pinned(int numa_node)`:
    - Computes `size = Capacity * sizeof(T)` rounded up to a 2 MiB (`2 * 1024 * 1024`) boundary.
    - Allocates anonymous private memory via `::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_LOCKED, -1, 0)`.
    - Calls `handle_critical_error("Hugepage allocation failed")` (from `hot_path_alignment.hpp`) if `mmap` returns `MAP_FAILED`.
    - When `numa_node != -1`, calls `numa_set_preferred(numa_node)` via `libnuma`.

## 3. References

1. Linux Kernel Documentation. "Hugetlbpage - Huge Page Support", kernel.org.
2. Drepper, Ulrich. "What Every Programmer Should Know About Memory", Red Hat, Inc., 2007.
