# SlabFlux Core: MPMC Hybrid Pool (`slabflux/core/mpmc_hybrid_pool.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::core`: Multi-Producer Multi-Consumer Hybrid Pool.

- Acquires a raw object pointer from the pool.
- Releases an object pointer back into the pool hierarchy.

## 2. Declared Symbols
- `class mpmc_hybrid_pool`
- `struct shard`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/core/thread_context.hpp`
