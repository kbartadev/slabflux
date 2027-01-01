# Blueprint: meta.hpp

**Header:** [`include/slabflux/core/meta.hpp`](../../../include/slabflux/core/meta.hpp)

## 1. Architectural Role
Provides minimal compile-time metaprogramming primitives in the `slabflux` namespace used by the pipeline dispatcher's topological sorting and tie-breaking mechanisms.

## 2. Core Components & API Quick-Reference
- **`template <typename... Args> struct typelist {};`**
  Core SFINAE typelist container used for compile-time type list representation and topological sorting.
- **`template <std::size_t N> struct priority`**
  Explicit priority tag for lateral tie-breaking during handler ordering.
  - `static constexpr std::size_t value = N;`

## 3. Integration & Constraints
- **Zero Runtime Overhead**: Purely compile-time empty tag types (`<cstddef>` only); no runtime state, alignment requirements, or threading constraints.
- **Header**: [`include/slabflux/core/meta.hpp`](../../../include/slabflux/core/meta.hpp)
- **Sibling Docs**: [foundation_meta.md](./foundation_meta.md), [blueprint_typelist_algebra.md](./blueprint_typelist_algebra.md), [blueprint_inverse_priority.md](./blueprint_inverse_priority.md)
