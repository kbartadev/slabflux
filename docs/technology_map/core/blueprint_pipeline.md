# Blueprint: pipeline.hpp

**Header:** [`include/slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)

## 1. Architectural Role
Unified integration (umbrella) header for the SlabFlux compile-time dispatch pipeline. It contains no types or logic of its own; instead, it pulls in the alignment primitives and all seven `slabflux/pipeline/` modules so consumers can include a single header under `slabflux/core/`.

## 2. Core Components & API Quick-Reference
`pipeline.hpp` aggregates the following headers (the `pipeline<Handlers...>` class template itself is defined in `dispatch_unroller.hpp`):
- [`hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)
- [`ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
- [`inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp)
- [`phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)
- [`context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)
- [`signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)
- [`dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)

## 3. Integration & Constraints
- **Header-Only Aggregation**: Pure `#pragma once` include facade; introduces no runtime state, alignment constraints, or threading assumptions beyond those of the included pipeline modules.
- **Header**: [`include/slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)
- **Sibling Docs**: [foundation_pipeline.md](./foundation_pipeline.md), [pipeline.md](./pipeline.md), [blueprint_dispatch_unroller.md](./blueprint_dispatch_unroller.md), [blueprint_phase_engine.md](./blueprint_phase_engine.md), [blueprint_signature_router.md](./blueprint_signature_router.md), [blueprint_context_vault.md](./blueprint_context_vault.md)
