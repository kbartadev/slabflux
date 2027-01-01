# Foundation: context_vault.hpp

**Header:** [`include/slabflux/core/context_vault.hpp`](../../../include/slabflux/core/context_vault.hpp)

## 1. Theoretical & Hardware Foundation

A compile-time context vault stores heterogeneous execution-state dependencies in a contiguous, statically typed container (such as a tuple or flat struct) rather than a heap-allocated `std::unordered_map` or type-erased service locator:

- **Zero-Lookup Static Indexing**: Resolving a dependency by type at compile time compiles to a fixed byte offset from the vault base pointer, eliminating hash computation and pointer chasing.
- **Cache Residency**: Packing co-accessed state into a single contiguous layout improves spatial locality in L1 data cache.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/context_vault.hpp`](../../../include/slabflux/core/context_vault.hpp)
- **Current Status:** `include/slabflux/core/context_vault.hpp` is currently an empty placeholder file (0 bytes) with no defined classes, structs, functions, or constants.

## 3. References

1. **Fowler, M.** (2004). *Inversion of Control Containers and the Dependency Injection pattern*.
2. **Vandevoorde, D., & Josuttis, N. M.** (2002). *C++ Templates*. (Tuple memory layout, variadic templates, and compile-time indexing).
