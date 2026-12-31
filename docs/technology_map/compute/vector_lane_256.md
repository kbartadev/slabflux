# SlabFlux Compute: Vector Lane 256 (`slabflux/compute/vector_lane_256.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::compute`: Fixed-point state engine (AVX2).

- State update.
- State sync.

## 2. Declared Symbols
- `struct vector_lane_256`

## 3. Internal Dependencies
- `slabflux/compute/simd_invariant_guard.hpp`
- `slabflux/core/hot_path_alignment.hpp`
