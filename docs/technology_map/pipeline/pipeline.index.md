# SLABFLUX Pipeline Technology Map: Index

## Why This Subsystem Exists
Runtime polymorphism (virtual tables, RTTI, and dynamic handler registries) introduces indirect branch mispredictions, prevents cross-handler compiler inlining, and adds nondeterministic dispatch overhead on the hot path. The Pipeline subsystem eliminates runtime dispatch overhead by resolving event inheritance DAGs, handler execution priorities, phase filtering, and callback signatures entirely at compile time.

## How It Fits Into SlabFlux
The Pipeline subsystem sits between event ingestion/conduits and domain business logic. Using C++ template metaprogramming and `if constexpr` unrolling, `pipeline<Handlers...>` flattens event-to-handler routing into a linear sequence of `SLAB_FORCE_INLINE` direct calls, feeding typed events and `context_vault` dependencies into user handlers with zero heap allocations or virtual dispatch.

## 1. Compile-Time Topology
- [Typelist Algebra Docs](./typelist_algebra.md) | [Foundation](./foundation_typelist_algebra.md) — Compile-time variadic `typelist` container and metafunctions (`list_at`, `contains`, `concat`, `unique`, `map`, `filter`) with zero runtime footprint.
- [Ancestor Expansion Foundation](./foundation_ancestor_expansion.md) — Computes transitive closures (`ancestors_t`) and descendant-count topological orderings (`topo_sort_t`, `leaf_topo_sort_t`) for event and handler DAGs at compile time.
- [Inverse Priority Docs](./inverse_priority.md) | [Foundation](./foundation_inverse_priority.md) — Extracts compile-time `priority` tokens, detects sibling priority collisions, and sorts `typelist` sequences by descendant count and priority.

## 2. Execution Routing
- [Signature Router Docs](./signature_router.md) | [Foundation](./foundation_signature_router.md) — Uses SFINAE probing (`signature_invoke`) to bind incoming events and contexts to each handler's exact `on()` callback signature without virtual tables.
- [Phase Engine Docs](./phase_engine.md) | [Foundation](./foundation_phase_engine.md) — Provides compile-time temporal phase registration (`REGISTER_PHASE`), mutual-exclusivity checks, and `constexpr` `phase_filter` pruning of inactive handlers.

## 3. Inline Unrolling
- [Dispatch Unroller Foundation](./foundation_dispatch_unroller.md) — Implements `pipeline<Handlers...>` to statically unroll sorted handler and event DAGs into direct, inlined calls with halt propagation and ephemeral `context_vault` synthesis.
