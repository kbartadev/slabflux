# SlabFlux Sys: Tier Guard ([`slabflux/sys/tier_guard.hpp`](../../../include/slabflux/sys/tier_guard.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** On servers with CXL memory expansion or persistent memory (PMEM), the OS kernel exposes CPU-less NUMA nodes as valid allocation targets. If a latency-critical slab or ring buffer silently spills or migrates onto a Far-Memory NUMA node, every cache miss incurs dramatically higher memory-access latency, ruining tail-latency SLAs without raising a standard allocation error.
- **What It Is For & Where It Fits:** `tier_guard` verifies at allocation time that virtual memory backs onto a local DRAM NUMA node with attached CPUs (`enforce_dram_locality(ptr, size)`), querying `get_mempolicy` and `libnuma` (`numa_node_to_cpus`) directly rather than parsing `sysfs`. It is called by `hugepage_allocator` (`slabflux/sys/hugepage_allocator.hpp`) immediately after mapping memory so any accidental placement on a CPU-less CXL/PMEM node fails fast with `std::runtime_error`.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`tier_guard` enforces memory-tiering locality for Slab allocations, ensuring that memory resides on Near-Memory (local DRAM) NUMA nodes and never spills into Far-Memory (CXL or PMEM expansion) nodes. It queries Linux NUMA page policy and `libnuma` CPU bitmasks directly, avoiding slow `sysfs` text parsing.

## 2. Data Structures, Memory Layout & Alignment
`tier_guard` is a stateless utility class containing only static methods (`enforce_dram_locality` and private `is_cxl_node`). It holds no instance fields and defines no alignment attributes.

## 3. Algorithms, Concurrency & Invariants
- **NUMA Node Resolution (`enforce_dram_locality(void* ptr, size_t size)`)**:
  - Calls `get_mempolicy(&node, nullptr, 0, ptr, MPOL_F_NODE | MPOL_F_ADDR)` to query the NUMA node backing the virtual address `ptr`.
  - Note: `size` is accepted in the signature for region-check API compatibility, while the current implementation inspects the page at `ptr`.
  - If `get_mempolicy` succeeds (`== 0`), invokes `is_cxl_node(node)`. If `true`, throws `std::runtime_error("Violation: Slab leaked into CXL memory!")`.
  - If `get_mempolicy` fails (returns non-zero), no exception is thrown.
- **CPU-Less Node Detection (`is_cxl_node(int node)`)**:
  - Allocates a `libnuma` bitmask via `numa_allocate_cpumask()`.
  - Queries CPUs attached to `node` via `numa_node_to_cpus(node, cpus)`.
  - **Fail-Open on Error**: If `numa_node_to_cpus` returns non-zero, frees the bitmask and returns `true` (treating an inaccessible node as CXL/Far-Memory).
  - Evaluates `numa_bitmask_weight(cpus) == 0`, frees the bitmask, and returns the result. A NUMA node with `0` usable execution cores is classified as a memory-only target (PMEM/CXL expansion).
- **Concurrency**: Stateless and thread-safe, relying on thread-safe `get_mempolicy` syscalls and per-call `numa_allocate_cpumask()`/`numa_free_cpumask()` allocations.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

class tier_guard {
public:
    static void enforce_dram_locality(void* ptr, size_t size);
};

} // namespace slabflux::sys
```
- **`static void enforce_dram_locality(void* ptr, size_t size)`**: Queries the NUMA node of `ptr` via `get_mempolicy(..., MPOL_F_NODE | MPOL_F_ADDR)` and throws `std::runtime_error` if the node has zero attached CPUs (or if `numa_node_to_cpus` fails).
