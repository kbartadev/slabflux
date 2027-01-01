# SlabFlux Core: Rank-Aware Allocator ([`rank_aware_allocator.hpp`](../../../include/slabflux/core/rank_aware_allocator.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

Standard sequential buffer allocations often land on the same physical DRAM rank or memory channel, creating memory-controller bank conflicts and throughput degradation when multiple hot buffers are streamed concurrently.

`rank_aware_allocator` mitigates bank and rank contention through `rank_aware_allocator::allocate_isolated_buffer(size_t size)`, which carves buffers from a shared hugepage region (`get_hugepage_base()`) at fixed 256 MB strides to spread concurrent buffers across DRAM banks and ranks. Engineers should use it during initialization (with external synchronization) when placing large, concurrently accessed ring or DMA buffers.

## 2. Data Structures, Memory Layout & Alignment
- **External Provider**: `extern "C" void* get_hugepage_base();` provides the base address of the hugepage-backed memory region.
- **`class rank_aware_allocator`**: Stateless utility class with a static allocation method.

## 3. Algorithms, Concurrency & Invariants
- `allocate_isolated_buffer(size_t size)` maintains a function-local `static uintptr_t current_offset = 0`.
- Computes `void* ptr = static_cast<char*>(get_hugepage_base()) + current_offset;` and advances `current_offset += (1024 * 1024 * 256);` (256 MB stride).
- Invariants & Edge Cases:
  - The `size` parameter is not currently used to scale the stride or perform bounds checking against the hugepage region; every call advances by a fixed 256 MB.
  - Because `current_offset` is a non-atomic `static` local variable, concurrent calls to `allocate_isolated_buffer` require external synchronization.

## 4. Public API & Signatures
```cpp
extern "C" void* get_hugepage_base();

namespace slabflux::core {
    class rank_aware_allocator {
    public:
        static void* allocate_isolated_buffer(size_t size);
    };
}
```
