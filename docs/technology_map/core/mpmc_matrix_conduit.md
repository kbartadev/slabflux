# SlabFlux Core: MPMC Matrix Conduit (`slabflux/core/mpmc_matrix_conduit.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::core`: Statically-Indexed Matrix.

- Statically targeted non-blocking push operation.
- Statically targeted vector batch pop pass utilizing your hardware optimizations.

## 2. Declared Symbols
- `class mpmc_matrix_conduit`
- `struct mpmc_lane`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
