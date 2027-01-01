# SlabFlux CORE: Stack ([`slabflux/core/stack.hpp`](../../../include/slabflux/core/stack.hpp))

## 1. Architectural Overview
Default OS-managed pthread stacks rely on demand-paged 4 KiB pages that can trigger minor page faults, TLB misses, or swap-induced jitter during deep call chains, and uniform stack base alignments across cores can cause L1 data-cache set thrashing.

`stack.hpp` addresses this in `namespace slabflux::core` via `slabflux::core::thread_stack_allocator`. Used during pinned worker-thread startup in the SlabFlux runtime, it pre-allocates and memory-locks (`mlock`) a HugePage region (with a standard-page fallback), places an MMU-enforced guard page (`PROT_NONE`) at the base of the mapping for predictable overflow trapping, and applies per-core L1 cache-set coloring before binding the stack to a POSIX thread via `pthread_attr_setstack` to guarantee fault-free, deterministic stack access.

## 2. Data Structures & Memory Layout
- `class thread_stack_allocator`: Stateless utility class providing `allocate_hugepage_stack`.
- **Allocated Region Layout** (total `stack_size`, default `2 * 1024 * 1024` bytes / 2 MiB):
  1. `[stack_ptr, stack_ptr + page_size)`: Hardware guard page (`PROT_NONE`), where `page_size = sysconf(_SC_PAGESIZE)`.
  2. `[stack_ptr + page_size, stack_ptr + page_size + cache_color_offset)`: Cache-coloring offset, where `cache_color_offset = (core_id % 8) * 64` bytes (0 to 448 bytes in 64-byte cache-line increments).
  3. `[colored_stack_ptr, colored_stack_ptr + colored_size)`: Usable thread stack passed to `pthread_attr_setstack`, with `colored_size = stack_size - page_size - cache_color_offset`.

## 3. Algorithms & Invariants
1. **HugePage Allocation & Fallback:**
   - Attempts `::mmap(nullptr, stack_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_STACK, -1, 0)`.
   - On `MAP_FAILED`, falls back to `::mmap` with `MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK`. Throws `std::bad_alloc` if the fallback also fails.
2. **Physical Pinning:**
   - Calls `::mlock(stack_ptr, stack_size)` to lock stack pages in RAM and prevent page faults/swapping.
3. **Hardware Guard Page:**
   - Calls `::mprotect(stack_ptr, sysconf(_SC_PAGESIZE), PROT_NONE)` so stack overflows trigger an immediate MMU page fault without software bounds checks.
4. **Cache-Set Coloring & Thread Binding:**
   - Computes `cache_color_offset = (core_id % 8) * 64` to stagger stack base addresses across cores.
   - Calls `::pthread_attr_setstack(&attr, colored_stack_ptr, colored_size)`. If non-zero, unmaps the region via `::munmap(stack_ptr, stack_size)` and throws `std::runtime_error("Failed to set pthread custom stack")`.
   - Returns the base `stack_ptr` of the `mmap` allocation.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    class thread_stack_allocator {
    public:
        static void* allocate_hugepage_stack(
            pthread_attr_t& attr,
            int core_id,
            size_t stack_size = 2 * 1024 * 1024);
    };
}
```

## 5. Internal Dependencies
None (uses POSIX/standard headers `<cstdint>`, `<sys/mman.h>`, `<pthread.h>`, `<stdexcept>`, and `<unistd.h>`).
