# SlabFlux Core: Local Pool (`slabflux/core/local_pool.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::core`: Single-threaded memory pool.

- Collective Reclamation: Links a batch of pointers to the free-list.
- Batch Allocation: Pulls a chain of nodes in a single cycle.
- Placement-new into physically pinned RAM.
- RAII Allocation with automatic reclamation.
- Ownership transfer from managed_data handle.

## 2. Declared Symbols
- `class local_pool`
- `struct payload_node`

## 3. Internal Dependencies
- `slabflux/core/managed_data.hpp`
- `slabflux/core/scoped_ptr.hpp`
