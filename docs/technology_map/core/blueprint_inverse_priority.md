# Blueprint: inverse_priority.hpp

**Header:** [`include/slabflux/pipeline/inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp)

## 1. Architectural Role
`inverse_priority.hpp` provides compile-time priority extraction, duplicate-priority detection, and static sorting predicates over `typelist<...>` collections in `slabflux::core` (with `slabflux::priority` exported into `slabflux`). It orders pipeline handlers deterministically at compile time without runtime sorting or virtual dispatch.

## 2. Core Components & API Quick-Reference
Defined in `slabflux::core` (and `slabflux::priority`):

- **`template <std::size_t N> struct priority`**
  Exposes `static constexpr std::size_t value = N;`. Also aliased as `slabflux::priority`.
- **`has_priority<T>` / `has_priority_v<T>`**
  Detects whether `typename T::priority` exists.
- **`priority_value<T>`**
  Extracts `T::priority::value` if `has_priority_v<T>` is `true`; otherwise defaults to `std::numeric_limits<std::size_t>::max()`.
- **`effective_priority<T>`**
  Currently aliases `priority_value<T>::value`.
- **`descendant_count<T>`**
  Placeholder trait currently fixed at `static constexpr std::size_t value = 1;`.
- **`priority_key<T>`**
  Holds `desc = descendant_count<T>::value` and `prio = effective_priority<T>::value`.
- **`priority_less<A, B>`**
  Compile-time comparator (`value` is `bool`): sorts primarily by `desc` descending (`A::desc > B::desc`), then by `prio` ascending (`A::prio < B::prio`, smaller number = higher precedence).
- **`duplicate_priority<A, B>`**
  `value` is `true` when `effective_priority<A>::value == effective_priority<B>::value`. Intended for sibling `static_assert` checks in sorting/graph modules.
- **`priority_sort<List>` / `priority_sort_t<List>`**
  Compile-time insertion sort over `typelist<...>` using `prio_insert` and `concat_t` (from `ancestor_expansion.hpp` / `typelist_algebra.hpp`).

## 3. Integration & Constraints
- **Compile-time only**: All traits and `priority_sort_t<List>` evaluate during compilation with zero runtime cost.
- **Note on `descendant_count`**: In the current header, `descendant_count<T>::value` is a placeholder (`1`) for all types, so `priority_sort` orders solely by `effective_priority<T>::value` ascending unless specialized.
- **Related headers & docs**:
  - [`include/slabflux/pipeline/inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp)
  - [`include/slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
  - [`include/slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)
  - [blueprint_ancestor_expansion.md](blueprint_ancestor_expansion.md)
