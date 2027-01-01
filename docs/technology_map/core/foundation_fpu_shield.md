# Foundation: FPU & SIMD State Shielding

**Header:** [`include/slabflux/sys/fpu_shield.hpp`](../../../include/slabflux/sys/fpu_shield.hpp)

## 1. Theoretical & Hardware Foundation

On x86-64 processors, IEEE-754 subnormal (denormal) floating-point numbers require microcode-assisted or multi-cycle hardware handling when encountered in arithmetic pipelines. Entering a subnormal regime can introduce order-of-magnitude latency spikes on deterministic hot paths.

The x86 SSE/AVX Floating-Point Control and Status Register (`MXCSR`) provides two hardware control bits to enforce constant-time floating-point behavior:
- **Flush-to-Zero (FTZ, bit 15, `0x8000`)**: Underflowed floating-point results are flushed directly to signed zero instead of producing denormalized outputs.
- **Denormals-Are-Zero (DAZ, bit 6, `0x0040`)**: Denormalized input operands are treated as zero before execution, avoiding subnormal operand stalls.

Combined with the default `MXCSR` state (`0x1F80`, all exceptions masked), enabling FTZ and DAZ yields `0x9FC0`. Using RAII scoping or explicit inline `ldmxcsr` transitions isolates latency-critical execution sections while preserving the caller's original `MXCSR` state on scope exit.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/sys/fpu_shield.hpp`](../../../include/slabflux/sys/fpu_shield.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::sys`):**
  - `struct fpu_control_word`: Defines compile-time `MXCSR` constants:
    - `static constexpr uint32_t MXCSR_FTZ_DAZ_ON = 0x9FC0` (`0x1F80 | 0x8000 | 0x0040`)
    - `static constexpr uint32_t MXCSR_DEFAULT = 0x1F80`
  - `class fpu_shield`:
    - Stores `uint32_t original_mxcsr_` captured in `fpu_shield() noexcept` via `_mm_getcsr()` before calling `engage()`.
    - Restores `original_mxcsr_` in `~fpu_shield() noexcept` via `asm volatile("ldmxcsr %0" : : "m"(original_mxcsr_) : "memory")`.
    - `static SLAB_FORCE_INLINE void engage() noexcept` loads `fpu_control_word::MXCSR_FTZ_DAZ_ON` (`0x9FC0`) via `ldmxcsr`.
    - `static SLAB_FORCE_INLINE void disengage() noexcept` restores `fpu_control_word::MXCSR_DEFAULT` (`0x1F80`) via `ldmxcsr`.

## 3. References

1. Intel Corporation. "Intel® 64 and IA-32 Architectures Optimization Reference Manual" (MXCSR Control, FTZ/DAZ).
