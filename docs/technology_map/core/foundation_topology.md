# Foundation: Hardware Topology & Hardware Alignment

## 1. Theoretical & Hardware Foundation

Deterministic low-latency execution depends on aligning software threads and memory arenas with the physical CPU socket, NUMA node, and cache hierarchy:

1. **Core Pinning & Real-Time Scheduling**:
   - Pinning worker threads to specific logical CPUs (`pthread_setaffinity_np` / `SetThreadAffinityMask`) and requesting real-time priority (`SCHED_FIFO`, priority 99 on Linux; `THREAD_PRIORITY_TIME_CRITICAL` on Windows) prevents OS scheduler migrations and cold-cache penalties.
2. **Cache-Slice Isolation (L1i & L2)**:
   - On Linux, sysfs topology files (`/sys/devices/system/cpu/cpu%d/cache/index2/shared_cpus_list` and `topology/thread_siblings_list`) allow runtime verification that paired threads (such as ingress and compute) do not share an L2 cache or physical-core SMT siblings (L1i/L1d).
3. **NUMA-Local HugePage Residency**:
   - Allocating 2 MB HugePages (`MAP_HUGETLB | MAP_HUGE_2MB | MAP_POPULATE | MAP_LOCKED` on Linux, `MEM_LARGE_PAGES` on Windows) with `mbind(..., MPOL_BIND, ..., MPOL_MF_STRICT)` and `madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)` eliminates cross-socket QPI/UPI memory hops and swap/page-fault jitter.
4. **Cache-Line Isolation (`CACHE_LINE_SIZE = 64`)**:
   - Padding independent hot fields to 64-byte boundaries prevents MESI false sharing across cores.

## 2. Grounding in Codebase

- [`include/slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp):
  - `slabflux::core::hardware_topology`: Provides `get_current_cpu()`, `pin_thread(uint32_t cpu_id)`, `verify_l2_isolation(int cpu1, int cpu2)`, `verify_l1i_isolation(int cpu1, int cpu2)`, `bind_memory_to_local_numa(void* ptr, size_t size)`, `allocate_on_local_node(size_t size, size_t alignment)`, and `deallocate_on_local_node(void* ptr, size_t size)`.
- [`include/slabflux/core/memory_topology.hpp`](../../../include/slabflux/core/memory_topology.hpp):
  - `slabflux::core::MemoryTopologyPolicy`: C++20 concept requiring `allocate`, `deallocate`, `lock`, `unlock`, and `advise`.
  - `slabflux::core::DefaultLinuxMemoryTopology` / `DefaultMemoryTopology`: `mmap`/`munmap`/`mlock`/`munlock`/`madvise` policy with HugePage-first fallback.
- [`include/slabflux/core/physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp):
  - `slabflux::core::CACHE_LINE_SIZE` (`64`), `padded_wrapper<T>`, and `numa_allocator`.

## 3. References

1. Intel Corporation. "Intel® 64 and IA-32 Architectures Optimization Reference Manual".
2. Lameter, Christoph. "NUMA (Non-Uniform Memory Access): An Overview", ACM Queue, 2004.
3. Levinthal, Jared. "Performance Analysis Guide for Intel® Core™ Microarchitecture".
4. DPDK Project Contributors. "Data Plane Development Kit (DPDK) Programmer's Guide".
