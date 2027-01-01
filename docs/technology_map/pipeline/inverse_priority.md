# SlabFlux Pipeline: Inverse Priority ([`slabflux/pipeline/inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp))

## 1. Architectural Overview
Sorting event handlers at runtime using `std::sort`, virtual comparators, or dynamic priority queues introduces runtime latency, memory overhead, and potential non-determinism if two sibling handlers share the same priority. In a deterministic DAG pipeline, handler execution order must be resolved and validated before runtime.

`inverse_priority` (`slabflux::core`, with `slabflux::priority` imported into `namespace slabflux`) is a zero-runtime-overhead compile-time metaprogramming module that extracts `priority` tokens from handler and event types, pairs them with `descendant_count` (from `ancestor_expansion`), detects sibling priority collisions via `duplicate_priority`, and orders `typelist` sequences using `priority_sort`. Sitting upstream of `ancestor_expansion` and `dispatch_unroller`, it guarantees deterministic compile-time topological ordering.

## 2. Data Structures, Memory Layout & Alignment
All constructs in this header are compile-time type traits and metafunctions with zero runtime memory footprint:
- `template <std::size_t N> struct priority` — Exposes `static constexpr std::size_t value = N`.
- `has_priority<T>` / `has_priority_v<T>` — SFINAE trait detecting `typename T::priority`.
- `priority_value_impl<T, HasPriority>` / `priority_value<T>` — Extracts `T::priority::value` if present, otherwise defaults to `std::numeric_limits<std::size_t>::max()`.
- `effective_priority<T>` — Resolves the effective priority value for `T` (currently aliases `priority_value<T>::value`).
- `descendant_count<T>` — Placeholder trait (`value = 1`) populated/specialized by the ancestor/parent expansion module.
- `priority_key<T>` — Combines `desc = descendant_count<T>::value` and `prio = effective_priority<T>::value`.
- `priority_less<A, B>` — Strict weak ordering predicate (`desc` descending, then `prio` ascending).
- `duplicate_priority<A, B>` — Evaluates to `true` when `effective_priority<A>::value == effective_priority<B>::value`.
- `prio_insert<List, T>` / `priority_sort<List>` / `priority_sort_t<List>` — Compile-time insertion sort over `typelist<Ts...>`.

## 3. Algorithms, Concurrency & Invariants
- **Total Topological Ordering**: `priority_less<A, B>::value` orders types first by `descendant_count` descending (nodes with more descendants execute earlier) and second by `effective_priority` ascending (smaller priority number executes earlier; unprioritized types default to `SIZE_MAX`).
- **Compile-Time Insertion Sort**: `priority_sort` recursively sorts the tail of a `typelist` and inserts each head type via `prio_insert` using `priority_less` and `concat_t`.
- **Sibling Conflict Detection**: `duplicate_priority<A, B>::value` allows sorting/expansion modules to enforce `static_assert(!duplicate_priority<A, B>::value, ...)` on siblings, preventing non-deterministic tie-breaking.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    template <std::size_t N> struct priority { static constexpr std::size_t value = N; };
    template <typename T> inline constexpr bool has_priority_v;
    template <typename T> struct priority_value;
    template <typename T> struct effective_priority;
    template <typename T> struct descendant_count;
    template <typename T> struct priority_key;
    template <typename A, typename B> struct priority_less;
    template <typename A, typename B> struct duplicate_priority;
    template <typename List> struct priority_sort;
    template <typename List> using priority_sort_t = typename priority_sort<List>::type;
}

namespace slabflux {
    using core::priority;
}
```

## 5. Internal Dependencies
- [`slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
