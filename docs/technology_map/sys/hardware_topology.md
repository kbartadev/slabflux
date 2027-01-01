# SlabFlux Sys: Hardware Topology ([`hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Standard OS thread schedulers and `malloc` allocators migrate threads across cores and sockets and allocate memory on arbitrary NUMA nodes. Cross-socket QPI/UPI memory accesses, L1i/L2 cache thrashing between SMT siblings or ingress/compute threads, and 4 KiB page-fault jitter destroy deterministic tail latency.
- **What It Is For & Where It Fits:** `hardware_topology` is the core silicon-placement and NUMA-pinning utility in `slabflux::core`. It pins threads to specific CPU cores with real-time scheduling (`pin_thread`), audits L1i/SMT and L2 cache isolation (`verify_l1i_isolation`, `verify_l2_isolation`), queries the active core (`get_current_cpu`), and allocates/binds hugepage-backed memory on the local NUMA node (`allocate_on_local_node`, `bind_memory_to_local_numa`, `allocate_huge_pinned`). Upstream subsystems including `rte::environment`, `sovereign_thread`, `fused_network_pipeline`, `bridge_sync`, `validation_pool`, and the lock-free MPMC conduits/pools rely on it for thread and memory placement.

## 1. Architectural Overview
SlabFlux considers the CPU not as a generic execution unit, but as a physical silicon landscape. The `hardware_topology` module interrogates and enforces strict geographical boundaries over memory controllers, PCIe lanes, and CPU cores to eliminate interconnect cross-talk and L3 cache misses.

## 2. NUMA Sovereignty
In multi-socket servers, accessing memory managed by a remote CPU socket (Cross-NUMA access) introduces devastating latency penalties.

### Topology Scanner
At boot, the `topology_scanner` utilizes `hwloc` (or native sysfs parsing) to map the physical motherboard. It identifies:
- Which CPU cores share the same L3 cache slice.
- Which NUMA node directly controls the PCIe slot hosting the primary network interface card (NIC).

### Strict Affinity Enforcement
The `topology_enforcer` ensures that the `baremetal_egress`, `af_xdp_ingress`, and `branchless_engine` threads are pinned exclusively to cores on the NIC's local NUMA node. Furthermore, all memory allocations (`hugepage_allocator`, `mpmc_pool`) are strictly bound to the local memory controller via `mbind()` and `set_mempolicy()`.

## 3. Cache Allocation Technology (Intel CAT)
Modern OS background tasks (SSH, metrics daemons) frequently pollute the L3 cache, evicting critical trading structures.

The `cache_partitioner` communicates directly with Intel's RDT (Resource Director Technology) MSRs:
- It slices the physical L3 cache into explicit partitions (Classes of Service).
- It assigns the SlabFlux deterministic cores to an isolated partition (e.g., granting them exclusive rights to 80% of the L3 cache).
- It forces all OS interrupts and background tasks into a restricted, non-overlapping partition, achieving true silicon isolation.

## 4. Hardware SMT/Hyper-Threading Resolution
Hyper-Threading shares physical ALU resources between logical cores. The topology engine actively identifies sibling threads. It mathematically prevents the deployment of critical hot-path loops on sibling pairs, guaranteeing 100% unimpeded execution port availability.

## API & Symbols Reference
- `get_current_cpu()`
- `sched_getcpu()`
- `pin_thread()`
- `verify_l2_isolation()`
- `verify_l1i_isolation()`
- `bind_memory_to_local_numa()`
- `allocate_on_local_node()`
- `deallocate_on_local_node()`
- `allocate_huge_pinned()`

## Internal Dependencies
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
