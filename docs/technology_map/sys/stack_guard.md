# SlabFlux Sys: Stack Guard ([`slabflux/sys/stack_guard.hpp`](../../../include/slabflux/sys/stack_guard.hpp))

## 1. Architectural Overview
Namespace: `slabflux::sys`

OS kernels demand-page thread stacks on first touch and can swap unlocked virtual pages out under memory pressure, causing unpredictable microsecond-to-millisecond minor or major page faults on deterministic hot paths during deep call chains or large local stack allocations.

`stack_guard` eliminates these runtime faults by pre-faulting stack pages and locking process memory at thread or engine initialization. Specifically, `stack_guard::pre_fault_stack(size_t stack_size_kb)` forces physical allocation of up to `16384` KiB of 4 KiB stack pages via non-inlined, tail-call-defeated recursion (`touch_pages`) and locks current and future process mappings into physical RAM via `::mlockall(MCL_CURRENT | MCL_FUTURE)`. It is called during engine and core initialization (for example, in `slabflux/core.hpp` and `slabflux/sovereign_core.hpp`) and should be invoked during startup before entering latency-critical loops.

## 2. Data Structures, Memory Layout & Alignment
`stack_guard` is a stateless utility class containing only static methods (`pre_fault_stack` and private `touch_pages`). It holds no instance fields and imposes no alignment attributes.

## 3. Algorithms, Concurrency & Invariants
- **Stack Size Clamping & Page Calculation**:
  - `pre_fault_stack(size_t stack_size_kb)` clamps `stack_size_kb` to a maximum of `16384` KiB (16 MiB) to avoid overflowing standard OS thread stacks.
  - Converts KiB to 4 KiB page count via `(clamped_kb + 3) / 4` (ceiling division).
- **Recursive Page Pre-Faulting (`touch_pages`)**:
  - Annotated with `[[gnu::noinline]]` to prevent the compiler from inlining or eliding the stack frames.
  - Allocates `volatile char page[4096]` on the stack, writes `0` to `page[0]` and `page[4095]`, and recurses with `pages_remaining - 1`.
  - After the recursive call returns, executes `page[0] = page[4095];` to defeat tail-call optimization (TCO), guaranteeing that all `pages` stack frames remain live simultaneously until the deepest page is faulted.
- **Process-Wide Memory Locking**:
  - After `touch_pages(pages)` unwinds, calls `::mlockall(MCL_CURRENT | MCL_FUTURE)` to lock all currently mapped and future virtual address space pages into physical RAM and prevent swapping.
- **Edge Cases & Concurrency**:
  - `pre_fault_stack` is `noexcept`; return value of `::mlockall` is not checked (e.g., if `RLIMIT_MEMLOCK` is insufficient, `mlockall` fails silently while stack pages remain pre-faulted).
  - Calling with `stack_size_kb > thread_stack_limit` (when below the 16 MiB clamp) will still cause a stack overflow; callers must ensure `stack_size_kb` fits within the thread's configured stack size.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

class stack_guard {
public:
    static SLAB_FORCE_INLINE void pre_fault_stack(size_t stack_size_kb) noexcept;
};

} // namespace slabflux::sys
```
- **`static SLAB_FORCE_INLINE void pre_fault_stack(size_t stack_size_kb) noexcept`**: Pre-faults up to `min(stack_size_kb, 16384)` KiB of stack memory in 4 KiB increments via `touch_pages`, then locks process memory with `::mlockall(MCL_CURRENT | MCL_FUTURE)`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — provides `SLAB_FORCE_INLINE`.
