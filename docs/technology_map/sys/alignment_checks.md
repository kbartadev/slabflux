# SlabFlux SYS: Alignment Checks ([`slabflux/sys/alignment_checks.hpp`](../../../include/slabflux/sys/alignment_checks.hpp))

## 1. Architectural Overview
In concurrent C++ structs, placing independently mutated fields (such as a producer head and consumer tail) within the same 64-byte L1 cache line causes false sharing, where core-to-core cache-coherency invalidations silently degrade lock-free throughput. Manual padding or `alignas` attributes are easy to break during struct refactors without automated verification.

`alignment_checks.hpp` provides `SLAB_ENFORCE_ISOLATION`, a zero-overhead `static_assert` guard that fails compilation if two struct members are separated by fewer than 64 bytes. It is designed for concurrent core data structures (such as lock-free SPSC conduits and validation pools) to enforce physical cache-line isolation at build time.

## 2. Data Structures, Memory Layout & Alignment
- **Macro**: `SLAB_ENFORCE_ISOLATION(Type, Member1, Member2)`
- **Compile-Time Constraint**:
  - Expands to `static_assert(offsetof(Type, Member2) - offsetof(Type, Member1) >= 64, "Physical isolation failed between " #Member1 " and " #Member2)`.
  - Assumes 64-byte L1 cache-line granularity.

## 3. Algorithms, Concurrency & Invariants
- **Ordering Requirement**: `offsetof` yields an unsigned `std::size_t`. `Member2` must be declared at a higher offset than `Member1`; otherwise `offsetof(Type, Member2) - offsetof(Type, Member1)` underflows as unsigned arithmetic.
- **Standard-Layout Requirement**: Because the macro relies on `offsetof`, `Type` must be a standard-layout type (or otherwise supported by the compiler's `offsetof` built-in).
- **Zero Runtime Overhead**: Evaluated entirely at compile time via `static_assert`.

## 4. Public API & Signatures
```cpp
#define SLAB_ENFORCE_ISOLATION(Type, Member1, Member2) \
    static_assert(offsetof(Type, Member2) - offsetof(Type, Member1) >= 64, \
    "Physical isolation failed between " #Member1 " and " #Member2)
```
- **Example Usage (from header)**:
  ```cpp
  // SLAB_ENFORCE_ISOLATION(spsc_conduit, push_head_, pop_tail_);
  ```

## 5. Internal Dependencies
None (uses only `<cstddef>` for `offsetof`).
