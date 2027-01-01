# SlabFlux Core: FPU Shield ([`fpu_shield.hpp`](../../../include/slabflux/sys/fpu_shield.hpp))

## 1. Architectural Overview
Under default IEEE-754 floating-point settings, denormal (subnormal) values trigger costly x86-64 CPU microcode assists, causing pipeline stalls and latency spikes of tens to hundreds of cycles on arithmetic hot paths. `slabflux::sys::fpu_shield` (together with `fpu_control_word`) provides hardware-level floating-point control register (`MXCSR`) management in the `slabflux::sys` namespace to enforce Flush-to-Zero (FTZ) and Denormals-Are-Zero (DAZ) modes via `MXCSR_FTZ_DAZ_ON` (`0x9FC0`). Available both as an RAII scope guard and via direct `engage()`/`disengage()` calls, it is used during core and runtime initialization (such as `core.hpp` and `sovereign_core.hpp`) as well as latency-critical compute scopes to ensure deterministic floating-point execution.

## 2. Data Structures, Memory Layout & Alignment
- **`struct fpu_control_word`**:
  - `static constexpr uint32_t MXCSR_FTZ_DAZ_ON = 0x9FC0`: Default `MXCSR` (`0x1F80`) combined with FTZ (`0x8000`, bit 15) and DAZ (`0x0040`, bit 6).
  - `static constexpr uint32_t MXCSR_DEFAULT = 0x1F80`: Standard x86-64 default `MXCSR` value.
- **`class fpu_shield`**:
  - `uint32_t original_mxcsr_`: Stores the `MXCSR` value captured on construction for RAII restoration.

## 3. Algorithms, Concurrency & Invariants
- **RAII Scope Guard**:
  - The constructor captures the calling thread's current `MXCSR` via `_mm_getcsr()` into `original_mxcsr_` and calls `engage()`.
  - The destructor restores `original_mxcsr_` via inline assembly `asm volatile("ldmxcsr %0" : : "m"(original_mxcsr_) : "memory")`.
- **Direct Control (`engage` / `disengage`)**:
  - `engage()` loads `fpu_control_word::MXCSR_FTZ_DAZ_ON` (`0x9FC0`) into `MXCSR` using `ldmxcsr`.
  - `disengage()` loads `fpu_control_word::MXCSR_DEFAULT` (`0x1F80`) into `MXCSR` using `ldmxcsr`.
- **Thread Scope**: `MXCSR` is a per-thread architectural register; `fpu_shield` affects only the thread executing the instructions.

## 4. Public API & Signatures
- `fpu_control_word::MXCSR_FTZ_DAZ_ON` (`0x9FC0`)
- `fpu_control_word::MXCSR_DEFAULT` (`0x1F80`)
- `fpu_shield() noexcept`
- `~fpu_shield() noexcept`
- `static SLAB_FORCE_INLINE void engage() noexcept`
- `static SLAB_FORCE_INLINE void disengage() noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
