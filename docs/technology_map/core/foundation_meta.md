# Foundation: meta.hpp

**Header:** [`include/slabflux/core/meta.hpp`](../../../include/slabflux/core/meta.hpp)

## 1. Theoretical & Hardware Foundation

Compile-time type-level programming in C++ enables zero-overhead static dispatch, dependency resolution, and topological ordering without runtime polymorphism, heap allocation, or virtual-table indirection. By encoding handler lists and tie-breaking priorities as types and `constexpr` values, all graph expansion and ordering decisions are resolved during template instantiation, leaving only direct, inlinable code paths at runtime.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/meta.hpp`](../../../include/slabflux/core/meta.hpp)
- **Namespace:** `slabflux`
- **Verified Symbols & Invariants:**
  - `template <typename... Args> struct typelist {};` — Parameter-pack container used as the core SFINAE typelist for compile-time topological sorting.
  - `template <std::size_t N> struct priority { static constexpr std::size_t value = N; };` — Compile-time constant wrapper for injecting explicit priority values used in lateral tie-breaking.

## 3. References

1. Vandevoorde, D., Josuttis, N.M., and Gregor, D. *C++ Templates: The Complete Guide*. Addison-Wesley, 2017.
2. Alexandrescu, Andrei. *Modern C++ Design: Generic Programming and Design Patterns Applied*. Addison-Wesley, 2001.
