# SlabFlux Pipeline: Ancestor Expansion ([`slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp))

## 1. Architectural Overview
Business logic often relies on hierarchical event structures (e.g., `MarketData` -> `Trade` -> `EquityTrade`). Naive C++ event hierarchies route derived events to base-class handlers through virtual dispatch, `dynamic_cast`, or runtime RTTI lookups, which introduce vtable indirection, branch misprediction, and runtime graph traversal on hot paths while preventing the compiler from inlining handler chains.

`ancestor_expansion` is a compile-time metaprogramming utility built on `typelist_algebra.hpp` that crawls hierarchical event `parents` typelists and mathematically flattens them into a topologically sorted Directed Acyclic Graph (DAG) with zero runtime cost. Consumed by `pipeline.hpp`, `dispatch_unroller.hpp`, and `inverse_priority.hpp` during `pipeline::dispatch()` instantiation, it ensures base-event handlers execute deterministically before their descendants whenever event schemas form an inheritance hierarchy requiring static, zero-RTTI dispatch ordering.

## 2. Compile-Time Implementation Directives
- **Transitive Closure**: Uses recursive type expansion to calculate the complete inheritance tree of the `parents` typelist without utilizing runtime RTTI or `dynamic_cast`.
- **Descendant Weighing**: Calculates descendant counts for every node. This creates deterministic topological weights used for sorting execution precedence.

## 3. Pipeline Integration
Executes during the instantiation of `pipeline::dispatch()`. It resolves the incoming physical event type into its full inheritance DAG, which is then fed into the `unroll_pipeline` template to trigger the exact sequence of typed user handlers.

## API & Symbols Reference
- `struct meta_traits`
- `struct normalize_list`
- `struct has_direct_parents`
- `struct has_meta_parents`
- `struct parents_of_impl`
- `struct meta_parents_extractor`
- `struct ancestors_impl`
- `struct expand`
- `struct is_ancestor_of`
- `struct descendant_count_in`
- `struct effective_priority`
- `struct topo_key`
- `struct topo_less`
- `struct topo_insert`
- `struct topo_sort_impl`
- `struct topo_sort`
- `struct leaf_topo_less`
- `struct leaf_topo_insert`
- `struct leaf_topo_sort_impl`
- `struct leaf_topo_sort`

## Internal Dependencies
- [`slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)
