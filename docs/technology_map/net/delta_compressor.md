# SlabFlux Net: Delta Compressor (`slabflux/net/delta_compressor.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: SIMD-accelerated delta compression.

- Identifies changed memory segments using AVX-512.

## 2. Declared Symbols
- `struct delta_block`
- `class delta_compressor`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
