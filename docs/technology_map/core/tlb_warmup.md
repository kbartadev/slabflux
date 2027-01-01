# SlabFlux Core: TLB Warmup & Pre-Faulting

**Header:** [`include/slabflux/core/tlb_warmup.hpp`](../../../include/slabflux/core/tlb_warmup.hpp)  
**Namespace:** `slabflux::core`

## 1. Architectural Overview
`tlb_warmup.hpp` mitigates non-deterministic latency spikes caused by lazy page faults and cold Translation Lookaside Buffer (TLB) entries during hot-path execution. Because operating systems allocate physical pages lazily on first touch, the initial hot-path accesses to a newly allocated arena trigger kernel minor page faults and cold TLB misses, resulting in multi-microsecond latency spikes.

To prevent this, `prime_tlb()` proactively prefetches and touches 2 MB HugePage-aligned strides across a virtual memory range using `_MM_HINT_T0` and `_mm_mfence()`, forcing physical page residency and populating TLB entries during initialization. It is typically called during startup immediately after NUMA or arena allocation (such as `hardware_topology::allocate_on_local_node`) on any latency-critical memory arena or slab pool before worker threads enter their processing loops.

## 2. Data Structures & Memory Layout
This header defines no structs, classes, or stateful data structures. It provides a single `static inline` utility function operating over a caller-supplied `(void* base, size_t size)` virtual address range using `<immintrin.h>` and `<xmmintrin.h>`.

## 3. Algorithms & Invariants
- **2 MB Stride Probing (`prime_tlb`)**:
  - Casts `base` to `const char* p` and iterates `i` from `0` while `i < size` in increments of `2 * 1024 * 1024` (2 MB).
  - At each stride offset, issues three L1 temporal prefetches (`_MM_HINT_T0`) at `p + i`, `p + i + 4096`, and `p + i + 8192`.
  - Executes `[[maybe_unused]] volatile char sink = *(p + i);` to force physical page residency and populate the TLB entry without introducing branch stalls.
- **Memory Ordering**: Concludes with `_mm_mfence()` so all prefetches and loads are ordered and complete before `prime_tlb()` returns.
- **Safety & Preconditions**: Marked `noexcept`. Callers must ensure `[base, base + size)` is a valid, mapped, readable memory region, and that `i + 8192` remains within the mapped allocation or guard tolerance when `size` is not a multiple of 2 MB.

## 4. Public API & Usage
```cpp
namespace slabflux::core {
    static inline void prime_tlb(void* base, size_t size) noexcept;
}
```

### Example
```cpp
void* arena = slabflux::core::hardware_topology::allocate_on_local_node(arena_bytes);
slabflux::core::prime_tlb(arena, arena_bytes);
```

## 5. Headers & Related Docs
- Header: [`include/slabflux/core/tlb_warmup.hpp`](../../../include/slabflux/core/tlb_warmup.hpp)
- Related Docs: [`topology.md`](./topology.md), [`hardware_topology.md`](./hardware_topology.md)
