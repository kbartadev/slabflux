# Blueprint: hugepage_allocator.hpp

**Header:** [`include/slabflux/core/hugepage_allocator.hpp`](../../../include/slabflux/core/hugepage_allocator.hpp)

## 1. Architectural Role
`hugepage_allocator.hpp` provides a strict 2 MB HugePage allocator (`allocate_huge_pinned`) for `slabflux::core` containers and ring buffers. It eliminates runtime TLB misses and page-fault jitter by pinning anonymous 2 MB huge pages into physical RAM and setting preferred NUMA node affinity.

## 2. Core Components & API Quick-Reference
Defined in namespace `slabflux::core`:

- **`template<typename T, size_t Capacity> inline T* allocate_huge_pinned(int numa_node)`**
  - Computes `size = Capacity * sizeof(T)` rounded up to the nearest 2 MB (`2 * 1024 * 1024`) boundary.
  - Allocates via `::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_LOCKED, -1, 0)`.
  - If `mmap` returns `MAP_FAILED`, calls `handle_critical_error("Hugepage allocation failed")` (which logs and calls `std::abort()`).
  - If `numa_node != -1`, calls `numa_set_preferred(numa_node)`.
  - Returns `reinterpret_cast<T*>(ptr)`.

## 3. Integration & Constraints
- **No fallback**: Unlike `hardware_topology::allocate_huge_pinned`, this header has no fallback to 4 KB pages—if hugepages are not pre-allocated in the kernel (`/proc/sys/vm/nr_hugepages`) or `RLIMIT_MEMLOCK` is insufficient, the process aborts immediately.
- **Linux/libnuma dependency**: Requires `<sys/mman.h>` and `<numa.h>` (`-lnuma`).
- **Related headers & docs**:
  - [`include/slabflux/core/hugepage_allocator.hpp`](../../../include/slabflux/core/hugepage_allocator.hpp)
  - [`include/slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)
  - [blueprint_hardware_topology.md](blueprint_hardware_topology.md)
