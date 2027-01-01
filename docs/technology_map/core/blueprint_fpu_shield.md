# Blueprint: FPU & SIMD State Shielding

**Header:** [`include/slabflux/sys/fpu_shield.hpp`](../../../include/slabflux/sys/fpu_shield.hpp)

## 1. Architectural Role
`fpu_shield.hpp` provides hardware-level MXCSR control in `namespace slabflux::sys` to prevent subnormal (denormal) floating-point microcode assists on hot execution paths. It enables Flush-to-Zero (FTZ) and Denormals-are-Zero (DAZ) either via an RAII scope guard or explicit static calls.

## 2. Core Components & API Quick-Reference
All symbols live in `namespace slabflux::sys`:

- **`struct fpu_control_word`**:
  - `static constexpr uint32_t MXCSR_FTZ_DAZ_ON = 0x9FC0;` — Default MXCSR (`0x1F80`) ORed with FTZ (bit 15, `0x8000`) and DAZ (bit 6, `0x0040`).
  - `static constexpr uint32_t MXCSR_DEFAULT = 0x1F80;` — Standard MXCSR value for restoration.
- **`class fpu_shield`**:
  - `fpu_shield() noexcept` — Captures the current MXCSR via `_mm_getcsr()` into `original_mxcsr_` and calls `engage()`.
  - `~fpu_shield() noexcept` — Restores `original_mxcsr_` using inline assembly `ldmxcsr`.
  - `static SLAB_FORCE_INLINE void engage() noexcept` — Loads `fpu_control_word::MXCSR_FTZ_DAZ_ON` via `ldmxcsr`.
  - `static SLAB_FORCE_INLINE void disengage() noexcept` — Loads `fpu_control_word::MXCSR_DEFAULT` via `ldmxcsr`.

## 3. Integration & Constraints
- **x86 / SSE Requirement**: Uses `<xmmintrin.h>` (`_mm_getcsr()`) and inline x86 `ldmxcsr` assembly with `"memory"` clobber.
- **Thread-Local State**: MXCSR is per-hardware-thread state; `fpu_shield` should be instantiated or `engage()`d on the target execution thread.
- **Header & Sibling Docs**:
  - [`include/slabflux/sys/fpu_shield.hpp`](../../../include/slabflux/sys/fpu_shield.hpp)
  - Sibling docs: [fpu_shield.md](fpu_shield.md), [foundation_fpu_shield.md](foundation_fpu_shield.md)
