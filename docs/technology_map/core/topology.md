# SlabFlux Core: Topology Architecture

**Headers:** [`hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp), [`memory_topology.hpp`](../../../include/slabflux/core/memory_topology.hpp), [`topology_traits.hpp`](../../../include/slabflux/core/topology_traits.hpp), [`static_topology.hpp`](../../../include/slabflux/sys/static_topology.hpp), [`topology_enforcer.hpp`](../../../include/slabflux/sys/topology_enforcer.hpp), [`topology_scanner.hpp`](../../../include/slabflux/sys/topology_scanner.hpp)  
**Namespaces:** `slabflux::core`, `slabflux::sys`

## 1. Architectural Overview
The SlabFlux topology subsystem governs the alignment between software execution stages, memory arenas, and physical hardware boundaries—including logical cores, L1i/L2/L3 caches, NUMA nodes, and static cluster peers. Without explicit hardware alignment, OS schedulers migrate threads across cores, allocate memory on remote NUMA nodes, and share L1i/L2/L3 caches between noisy neighbors, causing unpredictable tail latency; meanwhile, ad-hoc queue wiring between threads leads to false sharing and lock contention.

To establish a deterministic hardware-placement and inter-thread routing foundation for SlabFlux pipelines and conduits, the subsystem unifies thread pinning and NUMA/HugePage memory allocation (`hardware_topology`, `DefaultLinuxMemoryTopology`), compile-time conduit routing ([`topology_traits`](./topology_traits.md)), static cluster peer definitions (`static_topology`), and runtime affinity and cache-sharing checks (`topology_enforcer`, `topology_scanner`). Use these components when configuring thread-to-core pinning, NUMA-local arenas, or multi-lane conduit topologies.

## 2. Data Structures & Memory Layout
- **`slabflux::core::hardware_topology`**: Stateless utility struct providing static methods for CPU pinning, cache-isolation audits, NUMA memory binding, and 2 MB HugePage-aligned allocation.
- **`slabflux::core::MemoryTopologyPolicy` & `DefaultLinuxMemoryTopology`**: C++20 concept requiring `allocate`, `deallocate`, `lock`, `unlock`, and `advise`, implemented by `DefaultLinuxMemoryTopology` (aliased as `DefaultMemoryTopology`).
- **Route Adapters (`topology_traits.hpp`)**:
  - `spsc_route<T, Capacity>` — wraps `spsc_conduit<T, Capacity>&`.
  - `mpsc_fan_in_route<ConduitType, UpstreamProducers>` — wraps `std::array<ConduitType, UpstreamProducers>&`.
  - `spmc_shard_route<ConduitType, DownstreamConsumers>` — wraps `std::array<ConduitType, DownstreamConsumers>&` (requires power-of-two `DownstreamConsumers`).
  - `mpmc_crossbar_route<ConduitType, UpstreamProducers, DownstreamConsumers>` — wraps a 2D `GridMesh` of `ConduitType` indexed by `[consumer][producer]` (requires power-of-two `DownstreamConsumers`).
  - `sharded_matrix_route<T, IngressShards, ExecutionWidth>` — wraps `mpmc_matrix_conduit<T, 65536, IngressShards>&` bound to `my_assigned_lane_id_`.
- **`slabflux::sys::peer_node` & `slabflux::sys::static_topology`**: Compile-time `constexpr std::array<peer_node, 2>` mapping peer `id`, `ip`, `port`, and `is_local_cluster`.
- **`slabflux::sys::topology_enforcer` & `slabflux::sys::topology_scanner`**: Runtime core-affinity assertion (`verify_cpu_affinity`) and CPUID-based L3 sharing detection (`share_l3_cache`).

## 3. Algorithms & Invariants
- **Thread Pinning & Real-Time Scheduling (`hardware_topology::pin_thread`)**: On Linux, sets CPU affinity via `pthread_setaffinity_np` (wrapping `cpu_id % num_cores`) and attempts `SCHED_FIFO` priority `99` via `pthread_setschedparam` (logging a one-time warning if privileges are insufficient). On Windows, uses `SetThreadAffinityMask` and `THREAD_PRIORITY_TIME_CRITICAL`.
- **Cache Isolation Audits**:
  - `verify_l2_isolation(cpu1, cpu2)` compares `/sys/devices/system/cpu/cpu<N>/cache/index2/shared_cpus_list` on Linux.
  - `verify_l1i_isolation(cpu1, cpu2)` compares `/sys/devices/system/cpu/cpu<N>/topology/thread_siblings_list` on Linux.
  - `topology_scanner::share_l3_cache(cpu1, cpu2)` spawns threads pinned to each CPU, queries CPUID leaf `0x01` (`__get_cpuid`) to extract the initial APIC ID `(ebx >> 24) & 0xFF`, and checks `(apic1 & ~0x0F) == (apic2 & ~0x0F)`.
- **NUMA & HugePage Allocation**: `allocate_on_local_node` aligns size to `alignment` (default 2 MB), tries `mmap` with `MAP_HUGETLB | MAP_HUGE_2MB | MAP_POPULATE | MAP_LOCKED`, falls back to standard locked/populated pages if HugePages or `ulimit -l` fail, and calls `bind_memory_to_local_numa` (`mbind(..., MPOL_BIND, ..., MPOL_MF_STRICT)`). `DefaultLinuxMemoryTopology` follows a similar fallback chain and uses `madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)`.
- **Deterministic Affinity Enforcement**: `topology_enforcer::verify_cpu_affinity(expected_core)` checks `sched_getcpu()` and calls `std::abort()` on mismatch.
- **Vectorized Route Consumption**: `topology_traits.hpp` routes implement `consume_batch_vector` (up to 32 items per pop; 4-wide `__m256i` AVX2 `_mm256_load_si256` + `demuxer.dispatch_simd` when `__AVX2__` is defined, scalar fallback otherwise).

## 4. Public API & Usage
- `hardware_topology`: `get_current_cpu()`, `pin_thread(uint32_t)`, `verify_l2_isolation(int, int)`, `verify_l1i_isolation(int, int)`, `bind_memory_to_local_numa(void*, size_t)`, `allocate_on_local_node(size_t, size_t)`, `deallocate_on_local_node(void*, size_t)`, `allocate_huge_pinned<T, Capacity>(int)`.
- `DefaultLinuxMemoryTopology`: `allocate(size_t)`, `deallocate(void*, size_t)`, `lock(void*, size_t)`, `unlock(void*, size_t)`, `advise(void*, size_t)`.
- `topology_enforcer`: `verify_cpu_affinity(int)`, `verify_numa()`.
- `topology_scanner`: `share_l3_cache(int, int)`.

## 5. Headers & Related Docs
- Headers: [`hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp), [`memory_topology.hpp`](../../../include/slabflux/core/memory_topology.hpp), [`topology_traits.hpp`](../../../include/slabflux/core/topology_traits.hpp), [`static_topology.hpp`](../../../include/slabflux/sys/static_topology.hpp), [`topology_enforcer.hpp`](../../../include/slabflux/sys/topology_enforcer.hpp), [`topology_scanner.hpp`](../../../include/slabflux/sys/topology_scanner.hpp)
- Related Docs: [`blueprint_topology.md`](./blueprint_topology.md), [`foundation_topology.md`](./foundation_topology.md), [`hardware_topology.md`](./hardware_topology.md), [`topology_traits.md`](./topology_traits.md)
