# SlabFlux SYS: Alignment Checks ([`slabflux/sys/alignment_checks.hpp`](../../../include/slabflux/sys/alignment_checks.hpp))

## Background & Purpose
- **Why It Exists:** In concurrent C++ structs, placing independently mutated fields (such as a producer head and consumer tail) within the same 64-byte L1 cache line causes false sharing, where core-to-core cache-coherency invalidations silently degrade lock-free throughput. Manual padding or `alignas` attributes are easy to break during struct refactors without automated verification.
- **What It Is For & Where It Fits:** `alignment_checks.hpp` provides `SLAB_ENFORCE_ISOLATION`, a zero-overhead `static_assert` guard that fails compilation if two struct members are separated by fewer than 64 bytes. It is designed for concurrent core data structures (such as lock-free SPSC conduits and validation pools) to enforce physical cache-line isolation at build time.

## 1. Architectural Overview
`alignment_checks.hpp` provides compile-time structural false-sharing prevention for concurrent data structures. By enforcing a minimum 64-byte offset separation between struct or class members at compile time, it guarantees that independently mutated fields (such as producer and consumer indices in lock-free queues) reside on separate 64-byte cache lines.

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
