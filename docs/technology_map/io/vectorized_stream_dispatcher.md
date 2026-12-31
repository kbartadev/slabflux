# SlabFlux IO: Vectorized Stream Dispatcher (`slabflux/io/vectorized_stream_dispatcher.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::io`: True, zero-internal-buffer, high-speed event dispatcher.

- Specialized branchless sharding dispatcher for MPMC matrices.
- Practically proven, 8-wide high-speed distribution pass.

## 2. Declared Symbols
- `class vectorized_stream_dispatcher`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
