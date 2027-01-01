# Foundation: ancestor_expansion.hpp

**Header:** [`include/slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)

## 1. Theoretical & Hardware Foundation
In zero-overhead event/handler dispatch, polymorphic inheritance hierarchies cannot rely on runtime RTTI or virtual-table lookups on the hot path. `ancestor_expansion.hpp` computes the full transitive closure and topological ordering of a type DAG at compile time over `slabflux::core::typelist`:
- **Parent Extraction & Normalization:** `parents_of_t<T>` resolves immediate base types via a two-step SFINAE probe (`T::parents` first, then `slabflux::reflection::meta_traits<T>::parents`, defaulting to `typelist<>`), normalizing any `List<Ts...>` into `typelist<Ts...>` via `normalize_list_t`.
- **Transitive Closure (`ancestors_t<T>`):** Recursively computes `unique_t<concat_t<typelist<T>, ancestors(parents(T))>>`, terminating at root types whose `parents_of_t<T>` has size `0`.
- **Descendant-Count Topological Ordering:** Given a type list `List`, `descendant_count_in<T, List>` counts how many types `U` in `List` satisfy `is_ancestor_of_v<T, U>`. `topo_sort_t<List>` (root-first) and `leaf_topo_sort_t<List>` (leaf-first) perform compile-time insertion sort (`topo_insert`, `leaf_topo_insert`) using `topo_key<T, List>` (`desc` primary key: descending for `topo_sort`, ascending for `leaf_topo_sort`; `effective_priority<T>::value` ascending as tie-breaker when `desc <= 2`).
- **Zero Runtime Cost:** All graph traversals, deduplication, and sorting resolve to flat `typelist<...>` aliases (`event_dag_t<Event>`, `handler_dag_t<Handler>`) during template instantiation, leaving zero runtime metadata or heap allocations.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
- **Dependencies:** [`include/slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp), forward declaration of `slabflux::reflection::meta_traits<T>`.
- **Verified Symbols & Invariants:**
  - `slabflux::core::normalize_list<T>`, `normalize_list_t<T>`
  - `slabflux::core::has_direct_parents<T>`, `has_meta_parents<T>`, `parents_of_impl<T>`, `parents_of_t<T>`
  - `slabflux::core::ancestors_impl<T>`, `ancestors_t<T>`
  - `slabflux::core::is_ancestor_of<T, U>`, `is_ancestor_of_v<T, U>`, `descendant_count_in<T, List>`
  - `slabflux::core::topo_key<T, List>`, `topo_less<A, B, List>`, `topo_sort<List>`, `topo_sort_t<List>`
  - `slabflux::core::leaf_topo_less<A, B, List>`, `leaf_topo_sort<List>`, `leaf_topo_sort_t<List>`
  - `slabflux::core::event_dag_t<Event>`, `slabflux::core::handler_dag_t<Handler>`
  - `EXPECT_INHERITANCE(CLASS, ...)` — macro emitting a `static_assert` checking `std::is_same_v<::slabflux::core::parents_of_t<CLASS>, ::slabflux::core::typelist<__VA_ARGS__>>`.

## 3. References
1. **Cormen, T. H., et al.** (2009). *Introduction to Algorithms*. (Graph theory, transitive closures, and topological sorting logic).
