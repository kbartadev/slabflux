# SlabFlux Compute: SIMD Invariant Guard (`slabflux/compute/simd_invariant_guard.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::compute`: Absolute execution truncation for invariant violations.

- Deterministic ILP Window Enforceable

## 2. Declared Symbols
- `concept SimdCompatibleData`
- `concept PerfectSIMDUnroll`
- `concept DIWEnforceable`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
