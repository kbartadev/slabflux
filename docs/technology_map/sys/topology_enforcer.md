# SlabFlux SYS: Topology Enforcer ([`slabflux/sys/topology_enforcer.hpp`](../../../include/slabflux/sys/topology_enforcer.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** If a thread-pinning call is skipped, misconfigured, or overridden by container/cgroup CPU quotas, the OS scheduler silently migrates real-time worker threads across cores, destroying L1/L2 cache locality and causing cross-socket memory traffic without any immediate error.
- **What It Is For & Where It Fits:** `topology_enforcer` provides deterministic runtime verification of thread-to-core and NUMA placement. `verify_cpu_affinity(expected_core)` checks `sched_getcpu()` against the expected core and aborts immediately on mismatch, while `verify_numa()` is invoked during runtime startup by `ignition_manifest` (`slabflux/rte/ignition_manifest.hpp`) as a pre-flight topology gate.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`topology_enforcer.hpp` provides runtime CPU core pinning verification to detect and abort on thread-to-core affinity violations.

## 2. Data Structures & Memory Layout
`topology_enforcer` is a stateless class with no member fields.

## 3. Algorithms & Invariants

### CPU Affinity Verification (`verify_cpu_affinity`)
1. Queries the OS for the logical CPU currently executing the calling thread via `sched_getcpu()`.
2. Compares `current_cpu` against `expected_core`.
3. On mismatch, writes `[FATAL] Topology violation! Expected core: <expected_core> but running on: <current_cpu>\n` to `std::cerr` and invokes `std::abort()` for an immediate deterministic stop.

### NUMA Verification (`verify_numa`)
- Currently implemented as an empty `noexcept` stub (documented as a placeholder for validating `/proc/self/numa_maps` and thread affinity masks).

## 4. Public API

```cpp
namespace slabflux::sys {

    class topology_enforcer {
    public:
        inline void verify_cpu_affinity(int expected_core);
        static void verify_numa() noexcept;
    };

}
```

## 5. Internal Dependencies
None. This header depends only on `<sched.h>` and `<iostream>`.
