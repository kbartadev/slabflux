# Foundation: FPU Shield ([`slabflux/sys/fpu_shield.hpp`](../../../include/slabflux/sys/fpu_shield.hpp))

## 1. Theoretical & Hardware Foundation
In IEEE 754 floating-point arithmetic, subnormal (denormal) numbers—values smaller than the minimum normal magnitude—often trigger microcode-assist traps in x86-64 execution units, incurring tens to hundreds of cycles of latency per operation. In deterministic, low-latency pipelines, such data-dependent stalls break $O(1)$ execution bounds.

The `fpu_shield` eliminates subnormal microcode penalties at the hardware register level by configuring the x86-64 **MXCSR** (Multimedia Extensions Control and Status Register):
- **Flush-To-Zero (FTZ, bit 15, `0x8000`)**: Underflowing floating-point results are flushed directly to zero instead of producing subnormal values.
- **Denormals-Are-Zero (DAZ, bit 6, `0x0040`)**: Incoming subnormal operands are treated as zero by SSE/AVX floating-point units without invoking microcode assists.
- **Compile-Time Control Word & RAII Guard**: Starting from the standard default MXCSR (`0x1F80`, all exceptions masked), `fpu_control_word::MXCSR_FTZ_DAZ_ON` (`0x9FC0 = 0x1F80 | 0x8000 | 0x0040`) enables both FTZ and DAZ. `fpu_shield` provides both RAII scoping (saving the prior MXCSR via `_mm_getcsr()` on construction and restoring it via `ldmxcsr` on destruction) and static `SLAB_FORCE_INLINE` `engage()` / `disengage()` methods using `asm volatile("ldmxcsr %0" : : "m"(...) : "memory")`.

## 2. Grounding in Codebase
- [`include/slabflux/sys/fpu_shield.hpp`](../../../include/slabflux/sys/fpu_shield.hpp):
  - `struct fpu_control_word`: Defines `static constexpr uint32_t MXCSR_FTZ_DAZ_ON = 0x9FC0` and `static constexpr uint32_t MXCSR_DEFAULT = 0x1F80`.
  - `class fpu_shield`:
    - Constructor: Captures `original_mxcsr_ = _mm_getcsr()` and calls `engage()`.
    - Destructor: Restores `original_mxcsr_` via `ldmxcsr`.
    - `static SLAB_FORCE_INLINE void engage() noexcept`: Loads `MXCSR_FTZ_DAZ_ON` (`0x9FC0`) via `ldmxcsr`.
    - `static SLAB_FORCE_INLINE void disengage() noexcept`: Loads `MXCSR_DEFAULT` (`0x1F80`) via `ldmxcsr`.

## 3. References
1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*. (MXCSR register, FTZ/DAZ bits, and subnormal arithmetic penalties).
2. **Fog, A.** (2021). *Optimizing subroutines in assembly language*. (Subnormal floating-point penalties and MXCSR configuration).
