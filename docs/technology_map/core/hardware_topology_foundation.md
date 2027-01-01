# Foundation: Hardware Topology ([`slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp))

## 1. Theoretical & Hardware Foundation
- **Cache Locality & Core Pinning**: OS thread migration across cores invalidates warm L1/L2 cache state and incurs cross-core coherence traffic. Binding threads to specific logical CPUs (`pthread_setaffinity_np` on Linux, `SetThreadAffinityMask` on Windows) and elevating scheduling priority (`SCHED_FIFO` priority 99 on Linux, `THREAD_PRIORITY_TIME_CRITICAL` on Windows) minimizes preemption and preserves cache residency.
- **L1i / L2 Cache Isolation**: Simultaneous Multi-Threading (SMT) siblings share L1 instruction/data caches, and adjacent cores may share an L2 slice. Auditing Linux sysfs topology (`thread_siblings_list` and `cache/index2/shared_cpus_list`) verifies that latency-critical threads (e.g., ingress vs. compute) do not contend for the same physical L1i or L2 cache.
- **NUMA Affinity & HugePage Residency**: On multi-socket systems, accessing DRAM attached to a remote NUMA node incurs interconnect latency. Binding virtual memory pages to the thread's local NUMA node via `mbind(..., MPOL_BIND, ..., MPOL_MF_STRICT)` and allocating 2MB HugePages (`MAP_HUGETLB | MAP_HUGE_2MB | MAP_POPULATE | MAP_LOCKED`) reduces TLB misses and eliminates page-fault jitter.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp) (includes `slabflux/platform/os.hpp`, `<numa.h>`, `<numaif.h>`, `<sys/mman.h>`, `<pthread.h>`, `<sched.h>` on non-Windows).
- **Verified Symbols & Invariants**:
  - `struct hardware_topology` in `namespace slabflux::core`:
    - `get_current_cpu() noexcept`: Calls `sched_getcpu()` on POSIX or `GetCurrentProcessorNumber()` on Windows.
    - `pin_thread(uint32_t cpu_id)`: Pins the calling thread via `pthread_setaffinity_np` and attempts `SCHED_FIFO` priority `99` via `pthread_setschedparam` (or `SetThreadAffinityMask` + `THREAD_PRIORITY_TIME_CRITICAL` on Windows).
    - `verify_l2_isolation(int cpu1, int cpu2) noexcept`: Compares `/sys/devices/system/cpu/cpu%d/cache/index2/shared_cpus_list` on Linux; returns `true` if the lists differ.
    - `verify_l1i_isolation(int cpu1, int cpu2) noexcept`: Compares `/sys/devices/system/cpu/cpu%d/topology/thread_siblings_list` on Linux; returns `true` if the lists differ (or are empty).
    - `bind_memory_to_local_numa(void* ptr, size_t size)`: On multi-node Linux systems (`numa_available() >= 0 && numa_num_configured_nodes() > 1`), resolves `numa_node_of_cpu(sched_getcpu())` and calls `mbind(ptr, size, MPOL_BIND, &nodemask, max_node_bits, MPOL_MF_STRICT)`.
    - `allocate_on_local_node(size_t size, size_t alignment = 2 * 1024 * 1024)`: Aligns `size`, allocates via `mmap` with `MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_POPULATE | MAP_LOCKED` (plus `MAP_HUGE_2MB` when defined) with progressive fallbacks, then calls `bind_memory_to_local_numa`.
    - `deallocate_on_local_node(void* ptr, size_t size) noexcept`: Releases via `munmap` (2MB-aligned size) or `VirtualFree`.
    - `template<typename T, size_t Capacity> allocate_huge_pinned(int numa_node)`: Allocates 2MB-aligned `Capacity * sizeof(T)` memory with `MAP_HUGETLB | MAP_LOCKED` and fallbacks (calling `madvise(..., MADV_HUGEPAGE)` on standard-page fallback) and `numa_set_preferred(numa_node)` when `numa_node != -1`.

## 3. References
1. **Boyd-Wickizer, V., et al.** (2010). *An Analysis of Linux Scalability to Many Cores*. OSDI. (NUMA interconnect latency).
2. **Drepper, U.** (2007). *What Every Programmer Should Know About Memory*. (NUMA architectures and Thread Affinity).
3. **Broquedis, M., et al.** (2010). *hwloc: A Generic Framework for Managing Hardware Affinities in HPC Applications*. PDP.
