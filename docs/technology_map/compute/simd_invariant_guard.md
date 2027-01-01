# SlabFlux Compute: SIMD Invariant Guard ([`simd_invariant_guard.hpp`](../../../include/slabflux/compute/simd_invariant_guard.hpp))

## 1. Architectural Overview
Hand-written SIMD intrinsics in C++ can silently degrade or fault when pointers violate 32-byte (AVX2) or 64-byte (AVX-512) alignment, when loop unrolling exceeds physical YMM/ZMM register capacity and triggers stack spilling, or when NaN/Inf values propagate undetected through vector lanes. Placing runtime validation branches inline in hot loops also pollutes the L1 instruction cache.

To address this within `slabflux::compute`, `simd_invariant_guard.hpp` provides compile-time C++20 concepts (`SimdCompatibleData`, `PerfectSIMDUnroll`, `DIWEnforceable`), zero-overhead alignment verification hints and macros, optional numeric sanitizers, and a cold-path `simd_hardware_trap` routed to `core::handle_critical_error`. Consumed by SlabFlux vector lane processors such as `vector_lane_256`, it enforces **Deterministic ILP Window Enforcement (DIW-E)** at compile time with zero runtime cost, while marking failure paths `[[noreturn, gnu::cold]]` and `SLAB_COLD` so the compiler places error handling completely outside the hot-path L1 Instruction Cache.

## 2. Data Structures, Memory Layout & Alignment
This header defines C++20 concepts and preprocessor configuration macros rather than stateful classes:

### Configuration Macros
- `SLABFLUX_SIMD_NO_CHECKS` (commented out by default): When defined, disables runtime alignment checks in `SLAB_SIMD_CHECK_ALIGNMENT_64` and `SLAB_SIMD_CHECK_ALIGNMENT_32`, retaining only `__builtin_assume_aligned`.
- `SLABFLUX_SIMD_SANITIZE_NUMERICS` (commented out by default): When defined, enables `SLAB_SIMD_SANITIZE_FLOATS_512` (when `__AVX512F__` is defined) and `SLAB_SIMD_SANITIZE_FLOATS_256` (when `__AVX2__` is defined).

### C++20 Concepts
- `SimdCompatibleData<T>`: Requires `std::is_arithmetic_v<T> && sizeof(T) <= 8`.
- `PerfectSIMDUnroll<Lanes, Width>`: Requires `(Lanes > 0) && (Lanes % Width == 0)`.
- `DIWEnforceable<Capacity, SIMDWidth, UnrollFactor, MaxArchRegs>`:
  - `PerfectSIMDUnroll<Capacity, SIMDWidth>`
  - `(Capacity % (SIMDWidth * UnrollFactor) == 0)`
  - `((UnrollFactor * 3) <= MaxArchRegs)` — Assumes 3 architectural vector registers per unrolled lane (State, Input, and Temp) so the unrolled block fits within the physical register file (e.g., 16 YMM or 32 ZMM registers) without register spilling.

## 3. Algorithms, Concurrency & Invariants
- **Cold-Path Hardware Trap (`simd_hardware_trap`):**
  Calls `core::handle_critical_error(violation)` and immediately executes `__builtin_trap()`. Never returns.
- **Runtime Alignment Guards:**
  - `SLAB_SIMD_CHECK_ALIGNMENT_64(ptr)`: Checks `(reinterpret_cast<std::uintptr_t>(ptr) & 63) != 0` under `SL_UNLIKELY`; on failure, traps with `"SIMD Boundary Violation: Pointer not 64-byte aligned."`. Otherwise informs the optimizer via `__builtin_assume_aligned(ptr, 64)`.
  - `SLAB_SIMD_CHECK_ALIGNMENT_32(ptr)`: Checks `(reinterpret_cast<std::uintptr_t>(ptr) & 31) != 0` under `SL_UNLIKELY`; on failure, traps with `"SIMD Boundary Violation: Pointer not 32-byte aligned."`. Otherwise informs the optimizer via `__builtin_assume_aligned(ptr, 32)`.
  - When `SLABFLUX_SIMD_NO_CHECKS` is defined, both macros expand solely to `__builtin_assume_aligned`.
- **Numeric Sanitizers (when `SLABFLUX_SIMD_SANITIZE_NUMERICS` is defined):**
  - `sanitize_floats_512(__m512 v)` (under `__AVX512F__`): Uses `_mm512_fpclass_ps_mask(v, 0x99)` where `0x99` checks `0x01` (qNaN) | `0x80` (sNaN) | `0x08` (+Inf) | `0x10` (-Inf). Traps if `SL_UNLIKELY(bad_mask != 0)`.
  - `sanitize_floats_256(__m256 v)` (under `__AVX2__`): Uses `_mm256_cmp_ps(v, v, _CMP_UNORD_Q)` and `_mm256_movemask_ps(nan_check) != 0` to detect NaNs. Traps if non-zero.
  - When `SLABFLUX_SIMD_SANITIZE_NUMERICS` is not defined, `SLAB_SIMD_SANITIZE_FLOATS_512(vec)` and `SLAB_SIMD_SANITIZE_FLOATS_256(vec)` expand to no-ops.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {

    [[noreturn, gnu::cold]] SLAB_COLD inline void simd_hardware_trap(const char* violation) noexcept;

    template<typename T>
    concept SimdCompatibleData = std::is_arithmetic_v<T> && sizeof(T) <= 8;

    template<size_t Lanes, size_t Width>
    concept PerfectSIMDUnroll = (Lanes > 0) && (Lanes % Width == 0);

    template <size_t Capacity, size_t SIMDWidth, size_t UnrollFactor, size_t MaxArchRegs>
    concept DIWEnforceable =
        PerfectSIMDUnroll<Capacity, SIMDWidth> &&
        (Capacity % (SIMDWidth * UnrollFactor) == 0) &&
        ((UnrollFactor * 3) <= MaxArchRegs);

    // Available when SLABFLUX_SIMD_SANITIZE_NUMERICS and __AVX512F__ are defined:
    SLAB_FORCE_INLINE void sanitize_floats_512(__m512 v) noexcept;

    // Available when SLABFLUX_SIMD_SANITIZE_NUMERICS and __AVX2__ are defined:
    SLAB_FORCE_INLINE void sanitize_floats_256(__m256 v) noexcept;

} // namespace slabflux::compute
```

Macros:
- `SLAB_SIMD_CHECK_ALIGNMENT_64(ptr)`
- `SLAB_SIMD_CHECK_ALIGNMENT_32(ptr)`
- `SLAB_SIMD_SANITIZE_FLOATS_512(vec)`
- `SLAB_SIMD_SANITIZE_FLOATS_256(vec)`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
