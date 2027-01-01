# Foundation: vector_lane_engine.hpp

**Header:** [`include/slabflux/compute/vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp)

## 1. Theoretical & Hardware Foundation

`vector_lane_engine` maps a compile-time `KernelGraph` across contiguous, 64-byte-aligned arrays of homogeneous elements (`memory_state_`, `input_stream_`, `parameters_`) with zero branching:

1. **Cache-Line Tiling & Compile-Time Concept Guards**:
   - `T` must satisfy `SimdCompatibleData<T>` (`std::is_arithmetic_v<T> && sizeof(T) <= 8`), and `(sizeof(T) * Capacity) % 64 == 0` ensures arrays tile across 64-byte cache lines.
2. **Deterministic ILP Window Enforcement (DIW-E)**:
   - When `StrictDIWE` is `true` and `T` is `float`, `execute()` uses `if constexpr` with `DIWEnforceable<Capacity, SIMDWidth, UnrollFactor, MaxArchRegs>` to select 4x, 2x, or 1x unrolling without exceeding the architectural vector register file (32 ZMM registers for AVX-512, 16 YMM registers for AVX2):
     - **AVX-512 (`__AVX512F__`)**: Processes 16 `float` lanes per `__m512` (`_mm512_load_ps` / `_mm512_store_ps`), unrolling 64, 32, or 16 elements per iteration.
     - **AVX2 (`__AVX2__`)**: Processes 8 `float` lanes per `__m256` (`_mm256_load_ps` / `_mm256_store_ps`), unrolling 32, 16, or 8 elements per iteration.
     - **Scalar Fallback**: Loops over `Capacity` with `#pragma GCC unroll 4`.
   - When `SLABFLUX_SIMD_SANITIZE_NUMERICS` is defined, `SLAB_SIMD_SANITIZE_FLOATS_512` / `SLAB_SIMD_SANITIZE_FLOATS_256` trap on NaN/Infinity results via cold-path `simd_hardware_trap()`.

## 2. Grounding in Codebase

- [`include/slabflux/compute/vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp):
  - `slabflux::compute::vector_lane_engine<KernelGraph, T, Capacity, StrictDIWE = true>`:
    - `alignas(64)` class with `alignas(64)` arrays `memory_state_[Capacity]`, `input_stream_[Capacity]`, and `parameters_[Capacity]`.
    - `state()`, `inputs()`, `parameters()`, `set_expected_identity(uint32_t)`.
    - `execute()`: Dispatches `KernelGraph::template compute<__m512>`, `<__m256>`, or `<T>` across AVX-512, AVX2, and scalar paths.
    - `reset_state()`: Zeroes `memory_state_` using `_mm512_store_ps` / `_mm256_store_ps` / scalar loop.
- [`include/slabflux/compute/simd_invariant_guard.hpp`](../../../include/slabflux/compute/simd_invariant_guard.hpp):
  - Defines `SimdCompatibleData`, `PerfectSIMDUnroll`, `DIWEnforceable`, `simd_hardware_trap()`, `SLAB_SIMD_SANITIZE_FLOATS_512`, and `SLAB_SIMD_SANITIZE_FLOATS_256`.

## 3. References

1. Intel Corporation. "Intel® Intrinsics Guide" (AVX2/AVX-512 FMA).
2. Fog, Agner. "Instruction tables", Technical University of Denmark, 2024.
