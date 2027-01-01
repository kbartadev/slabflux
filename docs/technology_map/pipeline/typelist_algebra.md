# SlabFlux Pipeline: Typelist Algebra ([`slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp))

## 1. Architectural Overview
Standard runtime containers (`std::vector`, `std::unordered_set`, `std::type_index`) cannot be used to compute, deduplicate, or transform handler and event DAGs at compile time, and relying on runtime type registries incurs heap allocations, hashing, and dynamic dispatch overhead.

`typelist_algebra` (`slabflux::core`, with `slabflux::typelist` aliased into `namespace slabflux` via `using core::typelist;`) provides the foundational compile-time type container (`typelist<Ts...>`) and metafunctions (`list_size`, `list_at`, `contains`, `concat`, `unique`, `map`, `filter`) for the entire dispatcher, context-vault, phase-engine, and unroller. Sitting upstream of `phase_engine`, `inverse_priority`, `ancestor_expansion`, and `dispatch_unroller`, it enables the deterministic dispatcher to resolve complex Event and Handler topologies (Directed Acyclic Graphs) and event inheritance chains entirely during compilation for zero-overhead routing. Implemented in purely compile-time C++ template metaprogramming (`<type_traits>`, `<utility>`), all operations evaluate within the compiler frontend, yielding zero runtime footprint, zero dynamic allocations, and zero runtime state or concurrency concerns.

## 2. Data Structures, Memory Layout & Alignment
All constructs are stateless compile-time type containers, metafunctions, and variable/type aliases:
- `template <typename... Ts> struct typelist {};` — Variadic type container holding an ordered sequence of types `Ts...`. Occupies no runtime storage in typical metafunction usage (empty struct if instantiated).
- `template <typename List> struct list_size;` — Metafunction base; specialized for `typelist<Ts...>` to inherit from `std::integral_constant<std::size_t, sizeof...(Ts)>`.
- `template <std::size_t I, typename List> struct list_at;` — Zero-based indexed type lookup metafunction; base case `I == 0` defines `using type = T;`.
- `template <typename T, typename List> struct contains;` — Membership predicate metafunction inheriting from `std::true_type` or `std::false_type`.
- `template <typename... Lists> struct concat;` — Variadic typelist concatenation metafunction defining `using type = ...;`.
- `template <typename List> struct unique;` — Order-preserving deduplication metafunction defining `using type = ...;` (retains the last/trailing occurrence when earlier duplicates exist, via tail-first recursion and `prepend_if_not_contains`).
- `template <typename List, template <typename> class F> struct map;` — Functorial transformation metafunction applying `F<Ts>::type` across all elements of `typelist<Ts...>`.
- `template <typename List, template <typename> class Pred> struct filter;` — Predicate-based filtering metafunction retaining types `T` where `Pred<T>::value` is true.

## 3. Algorithms, Concurrency & Invariants
- **Indexed Access (`list_at`)**: Recursive head-peeling (`list_at<I - 1, typelist<Ts...>>`) terminating at `I = 0`. Out-of-bounds indices or empty lists fail at compile time due to incomplete specialization.
- **Membership Testing (`contains`)**: Linear recursive scan using `std::conditional_t<std::is_same_v<T, U>, std::true_type, contains<T, typelist<Us...>>>`, terminating with `std::false_type` on `typelist<>`.
- **Variadic Concatenation (`concat`)**: Left-associative pairwise pack expansion (`typelist<Ts..., Us...>`) followed by recursive reduction over `Rest...`. Empty `concat<>` yields `typelist<>`; single-list `concat<typelist<Ts...>>` is the identity.
- **Deduplication (`unique`)**: Recursively computes `tail_unique = typename unique<typelist<Ts...>>::type`, then uses `if constexpr (contains_v<T, typelist<Us...>>)` inside `prepend_if_not_contains(typelist<Us...>)` to prepend `T` only if it does not appear in `tail_unique`.
- **Mapping (`map`)**: Single-step pack expansion `typelist<typename F<Ts>::type...>`.
- **Filtering (`filter`)**: Recursively filters the tail (`tail = typename filter<typelist<Ts...>, Pred>::type`) and prepends `T` via `concat_t<typelist<T>, tail>` when `Pred<T>::value` evaluates to `true`.

## 4. Public API & Signatures
In `namespace slabflux::core`:
- `template <typename... Ts> struct typelist {};`
- `template <typename List> struct list_size;` (specialized for `typelist<Ts...>`)
- `template <std::size_t I, typename List> struct list_at;` and `template <std::size_t I, typename List> using list_at_t = typename list_at<I, List>::type;`
- `template <typename T, typename List> struct contains;` and `template <typename T, typename List> inline constexpr bool contains_v = contains<T, List>::value;`
- `template <typename... Lists> struct concat;` and `template <typename... Lists> using concat_t = typename concat<Lists...>::type;`
- `template <typename List> struct unique;` and `template <typename List> using unique_t = typename unique<List>::type;`
- `template <typename List, template <typename> class F> struct map;` and `template <typename List, template <typename> class F> using map_t = typename map<List, F>::type;`
- `template <typename List, template <typename> class Pred> struct filter;` and `template <typename List, template <typename> class Pred> using filter_t = typename filter<List, Pred>::type;`

In `namespace slabflux`:
- `using core::typelist;`
