# Blueprint: hardware_topology.hpp

**Header:** [`include/slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)

## 1. Architectural Role
`hardware_topology` provides deterministic thread-to-core pinning, cache-slice isolation verification, and NUMA-local memory allocation/binding. It eliminates OS scheduler thread migration and cross-socket QPI/UPI memory latency on hot-path execution threads.

## 2. Core Components & API Quick-Reference
All utilities live in `struct slabflux::core::hardware_topology` as static methods:

- **`static int get_current_cpu() noexcept`**
  Returns the executing CPU core ID (`sched_getcpu()` on Linux, `GetCurrentProcessorNumber()` on Windows).
- **`static void pin_thread(uint32_t cpu_id)`**
  Pins the calling thread to `cpu_id % num_cores` (`pthread_setaffinity_np` on Linux, `SetThreadAffinityMask` on Windows; throws `std::system_error` on failure). On Linux, attempts to set `SCHED_FIFO` priority `99` via `pthread_setschedparam` (logs a one-time warning to `std::cerr` if unprivileged). On Windows, sets `THREAD_PRIORITY_TIME_CRITICAL`.
- **`static bool verify_l2_isolation(int cpu1, int cpu2) noexcept`**
  On Linux, compares `/sys/devices/system/cpu/cpu<N>/cache/index2/shared_cpus_list` for `cpu1` and `cpu2`. Returns `true` if they do not share an L2 cache slice (returns `false` if `cpu1 == cpu2` or negative; returns `true` on non-Linux).
- **`static bool verify_l1i_isolation(int cpu1, int cpu2) noexcept`**
  On Linux, compares `/sys/devices/system/cpu/cpu<N>/topology/thread_siblings_list`. Returns `true` if `cpu1` and `cpu2` are not SMT siblings sharing L1i/L1d.
- **`static void bind_memory_to_local_numa(void* ptr, size_t size)`**
  On Linux (when `numa_available() >= 0 && numa_num_configured_nodes() > 1`), binds `[ptr, ptr + size)` to the current CPU's NUMA node via `mbind(..., MPOL_BIND, ..., MPOL_MF_STRICT)`. Throws `std::system_error` on failure.
- **`static void* allocate_on_local_node(size_t size, size_t alignment = 2 * 1024 * 1024)`**
  Allocates `alignment`-rounded memory using `mmap` with `MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_POPULATE | MAP_LOCKED` (plus `MAP_HUGE_2MB` when defined), falling back to standard pages (`MAP_POPULATE | MAP_LOCKED`, then `MAP_POPULATE`) and calling `bind_memory_to_local_numa`. On Windows, tries `MEM_LARGE_PAGES` via `VirtualAlloc` and pre-faults every 4 KB.
- **`static void deallocate_on_local_node(void* ptr, size_t size) noexcept`**
  Releases memory via `munmap` (rounded to 2 MB) on Linux or `VirtualFree` on Windows.
- **`template<typename T, size_t Capacity> static T* allocate_huge_pinned(int numa_node)`**
  Allocates `Capacity * sizeof(T)` rounded to 2 MB using `MAP_HUGETLB | MAP_LOCKED`, falling back to `MAP_LOCKED` + `madvise(MADV_HUGEPAGE)`, then plain `MAP_PRIVATE | MAP_ANONYMOUS` (throws `std::system_error` if all fail). Calls `numa_set_preferred(numa_node)` if `numa_node != -1` and multi-node NUMA is available.

## 3. Integration & Constraints
- **Startup-only**: `pin_thread`, `allocate_on_local_node`, and `allocate_huge_pinned` perform syscalls and may throw `std::system_error`; call during initialization, never on the hot path.
- **Privilege requirements**: `SCHED_FIFO`, `MAP_LOCKED`, and `MAP_HUGETLB` may require `CAP_SYS_NICE`, `CAP_IPC_LOCK`, elevated `ulimit -l`, and pre-allocated `/proc/sys/vm/nr_hugepages`.
- **Related headers & docs**:
  - [`include/slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)
  - [`include/slabflux/core/hugepage_allocator.hpp`](../../../include/slabflux/core/hugepage_allocator.hpp)
  - [blueprint_hugepage_allocator.md](blueprint_hugepage_allocator.md)
