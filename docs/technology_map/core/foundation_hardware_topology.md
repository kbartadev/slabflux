# Foundation: hardware_topology.hpp

**Header:** [`include/slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)

## 1. Theoretical & Hardware Foundation

On multi-core and multi-socket NUMA systems, thread migration, cross-socket memory access, and shared cache contention degrade tail latency:
- **Core Pinning & Real-Time Scheduling**: Pinning latency-critical threads to fixed logical CPUs preserves L1/L2 cache warmth and avoids OS scheduler migration. Applying real-time scheduling (`SCHED_FIFO` on Linux, `THREAD_PRIORITY_TIME_CRITICAL` on Windows) reduces preemption jitter.
- **L1i and L2 Cache Isolation**: Hyper-Threading (SMT) siblings share physical L1 instruction/data caches, and certain microarchitectures share L2 cache slices across cores. Verifying Linux sysfs topology (`thread_siblings_list` and `cache/index2/shared_cpus_list`) ensures ingress, clock, and compute threads do not thrash shared cache sets.
- **NUMA-Local & HugePage Memory Binding**: Allocating 2 MiB HugePages (`MAP_HUGETLB`) with physical locking (`MAP_LOCKED`) and pre-faulting (`MAP_POPULATE`) reduces TLB misses and eliminates minor page faults. Binding allocations to the executing thread's local NUMA node (`mbind` with `MPOL_BIND` and `MPOL_MF_STRICT`, or `numa_set_preferred`) prevents cross-socket interconnect latency.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)
- **Verified Symbols & Invariants (`struct slabflux::core::hardware_topology`):**
  - `static int get_current_cpu() noexcept`: Uses `sched_getcpu()` on POSIX and `GetCurrentProcessorNumber()` on Windows.
  - `static void pin_thread(uint32_t cpu_id)`: Pins the calling thread via `pthread_setaffinity_np` and attempts `pthread_setschedparam(..., SCHED_FIFO, &param)` with `sched_priority = 99` on Linux; uses `SetThreadAffinityMask` and `SetThreadPriority(..., THREAD_PRIORITY_TIME_CRITICAL)` on Windows.
  - `static bool verify_l2_isolation(int cpu1, int cpu2) noexcept`: On Linux, compares `/sys/devices/system/cpu/cpu%d/cache/index2/shared_cpus_list` for both CPUs; returns `true` if they differ.
  - `static bool verify_l1i_isolation(int cpu1, int cpu2) noexcept`: On Linux, compares `/sys/devices/system/cpu/cpu%d/topology/thread_siblings_list` for both CPUs; returns `true` if they differ (or if sysfs entries are empty).
  - `static void bind_memory_to_local_numa(void* ptr, size_t size)`: On Linux, when `numa_available() >= 0` and `numa_num_configured_nodes() > 1`, binds `ptr` to the local NUMA node of `sched_getcpu()` via `mbind(..., MPOL_BIND, ..., MPOL_MF_STRICT)`.
  - `static void* allocate_on_local_node(size_t size, size_t alignment = 2 * 1024 * 1024)`: Aligns size to `alignment`, allocates via `mmap` (`MAP_HUGETLB | MAP_POPULATE | MAP_LOCKED`, plus `MAP_HUGE_2MB` when defined) with fallbacks to standard locked and unlocked `MAP_POPULATE` pages, then calls `bind_memory_to_local_numa`. On Windows, uses `VirtualAlloc` (`MEM_LARGE_PAGES` with standard fallback) and touches every 4 KiB page.
  - `static void deallocate_on_local_node(void* ptr, size_t size) noexcept`: Releases memory via `munmap` (2 MiB-aligned size) on Linux or `VirtualFree` on Windows.
  - `template<typename T, size_t Capacity> static T* allocate_huge_pinned(int numa_node)`: Allocates 2 MiB-aligned `MAP_HUGETLB | MAP_LOCKED` memory with fallbacks to `MAP_LOCKED` + `madvise(..., MADV_HUGEPAGE)` and unlocked `mmap`, calling `numa_set_preferred(numa_node)` when `numa_node != -1` on multi-node systems.

## 3. References

1. Lameter, Christoph. "NUMA (Non-Uniform Memory Access): An Overview", ACM Queue, 2004.
2. Levinthal, Jared. "Performance Analysis Guide for Intel® Core™ Microarchitecture".
