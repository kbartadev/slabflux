# Blueprint: ancestor_expansion.hpp

**Header:** [`include/slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)

## 1. Architectural Role
`ancestor_expansion.hpp` provides compile-time inheritance graph expansion and deterministic topological sorting over `slabflux::core::typelist`. It resolves parent declarations for events and handlers and orders them at compile time so pipeline dispatch executes in a deterministic DAG order without runtime graph traversal.

## 2. Core Components & API Quick-Reference
All metafunctions live in `namespace slabflux::core` (using primitives from `slabflux/pipeline/typelist_algebra.hpp`):
- **Parent Discovery**:
  - `normalize_list<T>` / `normalize_list_t<T>` — Converts any `List<Ts...>` specialization into `typelist<Ts...>`.
  - `has_direct_parents<T>` — Detects `T::parents`.
  - `has_meta_parents<T>` — Detects `slabflux::reflection::meta_traits<std::remove_cv_t<T>>::parents`.
  - `parents_of_t<T>` — Resolves `T::parents` first, falling back to `meta_traits<T>::parents`, then `typelist<>`.
- **Recursive Ancestor Expansion**:
  - `ancestors_t<T>` — Recursively expands `parents_of_t<T>` and returns `unique_t<concat_t<typelist<T>, parent_anc>>`.
  - `is_ancestor_of<T, U>` / `is_ancestor_of_v<T, U>` — True if `T` appears in `ancestors_t<U>`.
  - `descendant_count_in<T, List>` — Counts how many types in `List` have `T` as an ancestor.
- **Compile-Time Topological Sorting**:
  - `effective_priority<T>` (forward-declared template) and `topo_key<T, List>` (`desc`, `prio`).
  - `topo_sort<List>` / `topo_sort_t<List>` — Insertion-sorts `List` by `desc` descending; for ties where `desc <= 2`, breaks ties by `prio` ascending.
  - `leaf_topo_sort<List>` / `leaf_topo_sort_t<List>` — Insertion-sorts `List` by `desc` ascending (leaf-first), breaking ties where `desc <= 2` by `prio` ascending.
- **DAG Aliases & Assertions**:
  - `event_dag_t<Event>` = `topo_sort_t<ancestors_t<Event>>`
  - `handler_dag_t<Handler>` = `topo_sort_t<ancestors_t<Handler>>`
  - `EXPECT_INHERITANCE(CLASS, ...)` — `static_assert` verifying `parents_of_t<CLASS>` equals `typelist<__VA_ARGS__>`.

## 3. Integration & Constraints
- **Compile-Time Only**: All expansion and sorting occurs in template metaprogramming; `effective_priority<T>` must be specialized/defined where `topo_sort` or `leaf_topo_sort` is instantiated.
- **Namespace Note**: Although the header resides under `include/slabflux/pipeline/`, its metafunctions are defined in `namespace slabflux::core`.
- **Header & Related Docs**:
  - Header: [`include/slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
  - Component & Related: [`ancestor_expansion.md`](ancestor_expansion.md), [`blueprint_typelist_algebra.md`](blueprint_typelist_algebra.md), [`blueprint_pipeline.md`](blueprint_pipeline.md)
