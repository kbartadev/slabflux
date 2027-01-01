# Foundation: typelist_algebra.hpp

**Header:** [`include/slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)

## 1. Theoretical & Hardware Foundation
In C++ template metaprogramming, a typelist is a compile-time sequence of types treated as a first-class algebraic value. By representing ordered type collections as parameter packs (`typelist<Ts...>`) and expressing transformations as recursive template specializations or pack expansions, all structural queries—indexing, membership testing, concatenation, deduplication, mapping, and filtering—are resolved entirely during compilation.

This compile-time algebra eliminates runtime type metadata (RTTI), virtual dispatch tables, and dynamic container allocations in downstream pipeline stages (such as dispatchers, phase engines, and unrollers). The resulting machine code contains only direct, statically known instantiations with zero runtime memory footprint for type-level bookkeeping.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)
- **Namespace:** `slabflux::core` (with `slabflux::typelist` re-exported into `slabflux`)
- **Verified Primitives:**
  - `typelist<Ts...>`: Empty tag struct carrying the variadic type pack.
  - `list_size<List>`: Evaluates `sizeof...(Ts)` via `std::integral_constant<std::size_t, sizeof...(Ts)>`.
  - `list_at<I, List>` / `list_at_t<I, List>`: Recursive compile-time indexing to extract the `I`-th type (`I == 0` base case).
  - `contains<T, List>` / `contains_v<T, List>`: Linear recursive membership check using `std::is_same_v` and `std::conditional_t`.
  - `concat<Lists...>` / `concat_t<Lists...>`: Variadic concatenation of zero or more `typelist` specializations.
  - `unique<List>` / `unique_t<List>`: Deduplicates a `typelist` using `if constexpr (contains_v<T, typelist<Us...>>)` while preserving tail order.
  - `map<List, F>` / `map_t<List, F>`: Applies a unary metafunction `template <typename> class F` across all elements via pack expansion `typelist<typename F<Ts>::type...>`.
  - `filter<List, Pred>` / `filter_t<List, Pred>`: Retains types where `Pred<T>::value` evaluates to `true` via `std::conditional_t` and `concat_t`.

## 3. References
1. **Alexandrescu, A.** (2001). *Modern C++ Design: Generic Programming and Design Patterns Applied*. (Foundational concepts of Typelists and compile-time type manipulation).
