# Foundation: HugePage Allocator ([`slabflux/core/hugepage_allocator.hpp`](../../../include/slabflux/core/hugepage_allocator.hpp))

## 1. Theoretical & Hardware Foundation
- **TLB Coverage via 2MB HugePages**: Standard 4KB virtual memory pages require many Translation Lookaside Buffer (TLB) entries to cover large working sets, increasing TLB miss rates and page-table walks. Allocating 2MB pages (`MAP_HUGETLB`) increases TLB coverage per entry by 512x.
- **Physical Memory Pinning (`MAP_LOCKED`)**: Combining `MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_LOCKED` in `mmap` requests pre-allocated hugepages locked in physical RAM, preventing swap-out and page-fault latency spikes on the hot path.
- **NUMA Locality**: Setting the preferred NUMA node via `numa_set_preferred(numa_node)` guides physical page backing toward the local memory controller, avoiding cross-socket interconnect latency.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/hugepage_allocator.hpp`](../../../include/slabflux/core/hugepage_allocator.hpp) (includes `<sys/mman.h>`, `<numa.h>`, and `slabflux/core/hot_path_alignment.hpp`).
- **Verified Symbols & Invariants**:
  - `template<typename T, size_t Capacity> inline T* allocate_huge_pinned(int numa_node)` in `namespace slabflux::core`:
    - Computes `size = Capacity * sizeof(T)` rounded up to a 2MB (`2 * 1024 * 1024`) boundary.
    - Calls `::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_LOCKED, -1, 0)`.
    - On `MAP_FAILED`, invokes `handle_critical_error("Hugepage allocation failed")`.
    - When `numa_node != -1`, calls `numa_set_preferred(numa_node)`.
    - Returns `reinterpret_cast<T*>(ptr)`.

## 3. References
1. **Drepper, U.** (2007). *What Every Programmer Should Know About Memory*. Red Hat, Inc. (Section on TLB structures and HugePage efficiencies).
2. **Gorman, M.** (2004). *Understanding the Linux Virtual Memory Manager*. Prentice Hall. (Chapter 9: Page Frame Reclamation and mlock constraints).
3. **Navarro, J., et al.** (2002). *Practical, transparent operating system support for superpages*. USENIX Symposium on Operating Systems Design and Implementation (OSDI).
