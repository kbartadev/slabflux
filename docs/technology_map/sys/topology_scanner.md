# SlabFlux SYS: Topology Scanner ([`slabflux/sys/topology_scanner.hpp`](../../../include/slabflux/sys/topology_scanner.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Passing data between an ingress core and a compute core across different CPU sockets or separate L3 cache domains (CCXs/chiplets) forces cache-line transfers over slower inter-socket or inter-die interconnects, inflating SPSC ring-buffer latency. Relying on `sysfs` topology files can also be misleading or unavailable inside restricted containers.
- **What It Is For & Where It Fits:** `topology_scanner` probes hardware topology directly via CPUID Leaf `0x01` initial APIC IDs on target logical CPUs to determine whether two cores share an L3 cache domain (`share_l3_cache`). Deployment and runtime setup code can call `enforce_proximity(ingress_cpu, compute_cpu)` to reject cross-L3 core pairings with a `std::runtime_error` before starting the pipeline.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`topology_scanner.hpp` provides hardware-level L3 cache proximity discovery and enforcement using CPUID Leaf `0x01` rather than container-exposed `sysfs` topology masks.

## 2. Data Structures & Memory Layout
`topology_scanner` is a stateless utility class with no member fields.

## 3. Algorithms & Invariants

### L3 Cache Sharing Discovery (`share_l3_cache`)
1. For each target logical CPU (`cpu1`, `cpu2`), spawns a short-lived `std::thread` and pins it to `target_cpu` using `CPU_ZERO`, `CPU_SET`, and `pthread_setaffinity_np(pthread_self(), sizeof(set), &set)`.
2. On successful affinity pinning, executes `__get_cpuid(1, &eax, &ebx, &ecx, &edx)` (CPUID Leaf `0x01`) and extracts the 8-bit initial APIC ID via `(ebx >> 24) & 0xFF`. If pinning or CPUID fails, returns the sentinel `0xFFFFFFFF`.
3. Joins the probe thread and returns `apic_id`.
4. **Fallback**: If either `apic1` or `apic2` equals `0xFFFFFFFF`, `share_l3_cache()` returns `true`.
5. **Proximity Heuristic**: Returns `(apic1 & ~0x0F) == (apic2 & ~0x0F)`, masking off the lower 4 bits of the 8-bit initial APIC ID to test whether both cores reside in the same L3 cache domain.

### Proximity Enforcement (`enforce_proximity`)
- Calls `share_l3_cache(ingress_cpu, compute_cpu)` and throws `std::runtime_error("Topology Violation: Ingress and Compute must share L3!")` if they do not share an L3 domain.

## 4. Public API

```cpp
namespace slabflux::sys {

    class topology_scanner {
    public:
        static bool share_l3_cache(int cpu1, int cpu2);
        static void enforce_proximity(int ingress_cpu, int compute_cpu);
    };

}
```

## 5. Internal Dependencies
None. This header depends only on standard and POSIX/x86 headers (`<string_view>`, `<cstdio>`, `<fcntl.h>`, `<unistd.h>`, `<thread>`, `<cpuid.h>`, `<pthread.h>`).
