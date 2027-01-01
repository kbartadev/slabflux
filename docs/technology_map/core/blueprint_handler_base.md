# Blueprint: handler_base.hpp

> [!NOTE]
> `handler_base.hpp` does not exist in `include/slabflux/`. Handler parent/dependency metadata is resolved directly via traits in [`include/slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp) without a CRTP base class.

## 1. Architectural Role
In the pipeline subsystem, handlers declare upstream dependencies (`parents` typelists) so the compile-time DAG builder can expand ancestors and determine execution order with zero virtual dispatch overhead. Rather than requiring handlers to inherit from a `handler_base` CRTP class, the engine inspects handler types directly using SFINAE/type-trait detection.

## 2. Core Components & API Quick-Reference
Parent typelist resolution is implemented in `slabflux::core` via [`ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp):

- **Direct member typelist**: `T::parents` (detected by `has_direct_parents<T>`).
- **External reflection traits**: `slabflux::reflection::meta_traits<T>::parents` (detected by `has_meta_parents<T>`).
- **Typelist normalization**: `normalize_list<T>` / `normalize_list_t<T>` converts any `List<Ts...>` template specialization into `slabflux::core::typelist<Ts...>`.

## 3. Integration & Constraints
- **Zero virtual overhead**: All dependency resolution occurs at compile time via `parents_of_impl<T>` and `typelist_algebra.hpp` primitives.
- **No CRTP base required**: User handler structs only need a `using parents = ...;` type alias (or a `slabflux::reflection::meta_traits<T>` specialization).
- **Related headers & docs**:
  - [`include/slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
  - [`include/slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)
  - [blueprint_ancestor_expansion.md](blueprint_ancestor_expansion.md)
