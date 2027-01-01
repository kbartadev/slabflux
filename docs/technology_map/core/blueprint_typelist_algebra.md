# Blueprint: typelist_algebra.hpp

**Header:** [`include/slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)

## 1. Architectural Role
Provides the compile-time type-level list primitives in `slabflux::core` (with `slabflux::typelist` aliased into `slabflux`) used by the dispatcher, context vault, phase engine, and dispatch unroller to compose and deduplicate event and handler type sets with zero runtime overhead.

## 2. Core Components & API Quick-Reference
All metafunctions reside in `namespace slabflux::core`:

| Symbol | Parameters | Result / Value |
|---|---|---|
| `typelist<Ts...>` | `typename... Ts` | Empty tag struct holding parameter pack `Ts...` |
| `list_size<List>` | `typelist<Ts...>` | Inherits `std::integral_constant<std::size_t, sizeof...(Ts)>` |
| `list_at<I, List>` / `list_at_t<I, List>` | `std::size_t I`, `typelist<Ts...>` | `type` is the `I`-th element (`0`-indexed) |
| `contains<T, List>` / `contains_v<T, List>` | `typename T`, `typelist<...>` | `std::true_type` / `std::false_type` (`std::is_same_v` match) |
| `concat<Lists...>` / `concat_t<Lists...>` | `typelist<...>...` | Left-to-right flattened `typelist<...>` |
| `unique<List>` / `unique_t<List>` | `typelist<Ts...>` | Deduplicated `typelist<...>` preserving last-seen order |
| `map<List, F>` / `map_t<List, F>` | `typelist<Ts...>`, `template <typename> class F` | `typelist<typename F<Ts>::type...>` |
| `filter<List, Pred>` / `filter_t<List, Pred>` | `typelist<Ts...>`, `template <typename> class Pred` | `typelist<...>` keeping `T` where `Pred<T>::value` is true |

## 3. Integration & Constraints
- **Compile-Time Only**: All operations are pure template metafunctions (`<type_traits>`, `<utility>`) with zero runtime footprint or allocations.
- **Template Template Signatures**: `map` expects `F` to expose a nested `::type` member; `filter` expects `Pred` to expose a static `::value` convertible to `bool`.
- **Recursive Depth**: `list_at`, `contains`, `unique`, and `filter` recurse linearly over `sizeof...(Ts)`, so very large typelists are subject to compiler template instantiation depth limits.
- **Headers & Sibling Docs**: [`typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp), [`blueprint_pipeline.md`](./blueprint_pipeline.md), [`foundation_pipeline.md`](./foundation_pipeline.md).
