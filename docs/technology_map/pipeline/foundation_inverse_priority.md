# Foundation: inverse_priority.hpp

**Header:** [`include/slabflux/pipeline/inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp)

## 1. Theoretical & Hardware Foundation
When multiple handlers or event nodes occupy the same topological tier in a DAG, deterministic dispatch requires a total order that can be resolved completely at compile time:
- **Inverse Priority Semantics:** `priority<N>` encodes precedence as a compile-time `std::size_t` where smaller numeric values represent higher priority (`0` is highest precedence). Types without a nested `T::priority` alias default to `std::numeric_limits<std::size_t>::max()` (lowest precedence).
- **Composite Topological Key:** `priority_key<T>` pairs `desc` (`descendant_count<T>::value`) and `prio` (`effective_priority<T>::value`). `priority_less<A, B>` orders types with more descendants first (`desc` descending) and breaks ties by inverse priority (`prio` ascending).
- **Compile-Time Insertion Sort & Sibling Conflict Detection:** `priority_sort_t<List>` sorts a `typelist` at compile time via recursive insertion (`prio_insert`, `priority_sort`), while `duplicate_priority<A, B>` provides a compile-time predicate (`effective_priority<A>::value == effective_priority<B>::value`) for detecting ambiguous sibling priorities.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/pipeline/inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp)
- **Dependencies:** [`include/slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp).
- **Verified Symbols & Invariants:**
  - `slabflux::core::priority<std::size_t N>` (re-exported as `slabflux::priority`)
  - `slabflux::core::has_priority<T>`, `has_priority_v<T>`, `priority_value_impl<T>`, `priority_value<T>`, `effective_priority<T>`
  - `slabflux::core::descendant_count<T>` (placeholder returning `1`; `ancestor_expansion.hpp` computes `descendant_count_in<T, List>`)
  - `slabflux::core::priority_key<T>`, `priority_less<A, B>`, `duplicate_priority<A, B>`
  - `slabflux::core::prio_insert<List, T>`, `priority_sort<List>`, `priority_sort_t<List>`

## 3. References
1. **Tarjan, R. E.** (1972). *Depth-First Search and Linear Graph Algorithms*. (Topological sorting foundations).
