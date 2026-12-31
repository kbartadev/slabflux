# SlabFlux Core: SPSC Ring Pool (`slabflux/core/spsc_ring_pool.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::core`: Concept enforcement to match the SPSC standards.

- SPSC-backed Memory Pool.
- Collapses ownership and returns memory to the free-ring.
- Collective Reclamation: Vectorized return to the free-ring.
- Collective Acquisition: Batch pull from the free-ring.
- Managed Allocation.

## 2. Declared Symbols
- `concept SlabElementSPSC`
- `class spsc_ring_pool`
- `struct storage_node`

## 3. Internal Dependencies
- `slabflux/core/managed_data.hpp`
- `slabflux/core/mpsc_hybrid_pool.hpp`
- `slabflux/core/scoped_ptr.hpp`
- `slabflux/core/spsc_ring_conduit.hpp`
- `slabflux/core/wire_frame_lsn.hpp`
