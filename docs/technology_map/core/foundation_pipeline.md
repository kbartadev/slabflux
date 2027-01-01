# Foundation: pipeline.hpp

**Header:** [`include/slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)

## 1. Theoretical & Hardware Foundation

Static event-dispatch pipelines resolve handler dependencies, topological ordering, execution phases, and call-signature routing entirely at compile time. By assembling the typelist algebra, ancestor graph expansion, priority tie-breaking, phase partitioning, context storage, signature routing, and loop unrolling modules behind a single core integration header, downstream translation units obtain a unified static-dispatch pipeline without runtime graph traversal or virtual dispatch overhead.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)
- **Namespace:** `slabflux::core`
- **Verified Structure & Included Modules:**
  - `pipeline.hpp` is an integration/umbrella header that defines no classes or functions of its own; as noted in its source comments, the `template <typename... Handlers> class pipeline` definition resides in `slabflux/pipeline/dispatch_unroller.hpp`.
  - Composes the following headers in order:
    - `slabflux/core/hot_path_alignment.hpp`
    - `slabflux/pipeline/typelist_algebra.hpp`
    - `slabflux/pipeline/ancestor_expansion.hpp`
    - `slabflux/pipeline/inverse_priority.hpp`
    - `slabflux/pipeline/phase_engine.hpp`
    - `slabflux/pipeline/context_vault.hpp`
    - `slabflux/pipeline/signature_router.hpp`
    - `slabflux/pipeline/dispatch_unroller.hpp`

## 3. References

1. Alexandrescu, Andrei. *Modern C++ Design*. Addison-Wesley, 2001.
2. Kahn, Arthur B. "Topological sorting of large networks", *Communications of the ACM*, 1962.
3. Gamma, Erich, et al. *Design Patterns*. Addison-Wesley, 1994.
