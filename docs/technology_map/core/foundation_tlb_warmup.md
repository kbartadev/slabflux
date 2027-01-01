# Foundation: TLB Warmup & Memory Pre-Faulting

**Header:** [`include/slabflux/core/tlb_warmup.hpp`](../../../include/slabflux/core/tlb_warmup.hpp)

## 1. Theoretical & Hardware Foundation

Even after `mmap` reserves virtual address space, first-touch page faults and cold Translation Lookaside Buffer (TLB) entries introduce microsecond-scale jitter on the first pass through a memory region:

1. **2 MB HugePage Stride Probing**:
   - Stepping by `2 * 1024 * 1024` bytes (2 MB) aligns with standard x86-64 2 MB huge-page boundaries.
2. **Hardware Prefetch & Physical Residency**:
   - Issuing `_mm_prefetch(..., _MM_HINT_T0)` at offsets `+0`, `+4096`, and `+8192` within each 2 MB stride hints the CPU to bring those cache lines into L1/all cache levels.
   - Performing a `volatile char` read (`volatile char sink = *(p + i)`) forces the hardware page-table walk and ensures the page is resident and mapped in the TLB without the compiler optimizing away the load.
   - A trailing `_mm_mfence()` serializes memory operations before the caller enters the hot path.

## 2. Grounding in Codebase

- [`include/slabflux/core/tlb_warmup.hpp`](../../../include/slabflux/core/tlb_warmup.hpp):
  - `slabflux::core::prime_tlb(void* base, size_t size) noexcept`: Iterates `i` from `0` to `size` in `2 * 1024 * 1024` increments, issues `_mm_prefetch(p + i, _MM_HINT_T0)`, `_mm_prefetch(p + i + 4096, _MM_HINT_T0)`, and `_mm_prefetch(p + i + 8192, _MM_HINT_T0)`, performs `[[maybe_unused]] volatile char sink = *(p + i)`, and concludes with `_mm_mfence()`.

## 3. References

1. Drepper, Ulrich. "What Every Programmer Should Know About Memory", Red Hat, Inc., 2007 (Translation Lookaside Buffer mechanics).
2. Intel Corporation. "Intel® 64 and IA-32 Architectures Software Developer’s Manual", Volume 3: System Programming Guide (Memory Management).
