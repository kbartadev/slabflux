# SlabFlux Core: MPSC Hybrid Pool (`slabflux/core/mpsc_hybrid_pool.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::core`: Concept enforcement to match the MC/SC standards.

- Physical Allocation.
- C Pool.
- Epoch-Based Reclamation Metaprogramming.
- Batch Acquisition. Reduces synchronization tax by grabbing a chain in 1 transaction.
- Managed Allocation.

## 2. Declared Symbols
- `concept SlabElementHybrid`
- `class os_memory_provider`
- `class mpsc_hybrid_pool`
- `struct node`
- `struct epoch_nexus`

## 3. Internal Dependencies
- `slabflux/core/wire_frame_lsn.hpp`
- `slabflux/platform/os.hpp`
