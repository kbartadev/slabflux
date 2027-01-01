# Foundation: conduit.hpp

**Header:** [`include/slabflux/core/conduit.hpp`](../../../include/slabflux/core/conduit.hpp)

## 1. Theoretical & Hardware Foundation

`conduit.hpp` establishes a compile-time transport abstraction for deterministic, single-digit-microsecond inter-thread communication using C++20 `concept` constraints:

- **Zero-Overhead Static Polymorphism**: By constraining queue implementations via the `Conduit` concept rather than virtual base classes, callers avoid vtable pointer indirection and retain full inlining across ingress and egress boundaries.
- **Unified Producer/Consumer Contract**: All compliant conduits expose symmetric blocking (`push`, `pop`) and non-blocking (`try_push`, `try_pop`) primitives, direct ingress framing (`on_raw_frame`), and vectorized/batched draining (`pop_batch`) to amortize atomic index synchronization over multiple items.
- **Micro-Architectural Alignment**: As documented in the header's API contract, underlying conduit implementations isolate producer and consumer state on 64-byte cache-line boundaries to prevent MESI false sharing, and use software prefetching and SIMD batching on hot paths.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/conduit.hpp`](../../../include/slabflux/core/conduit.hpp)
- **Included Transport Implementations:**
  - `slabflux/core/spsc_conduit.hpp`
  - `slabflux/core/spsc_ring_conduit.hpp`
  - `slabflux/core/mpmc_conduit.hpp`
- **Verified Symbols:**
  - `slabflux::core::Conduit<C, T>` (`concept`): requires `push(item)`, `try_push(item)`, `on_raw_frame(item, res)` (all convertible to `bool`), `pop()` (returning `T`), `try_pop(out)` (convertible to `bool`), and `pop_batch(batch, count)` (convertible to `size_t`).
  - `slabflux::core::conduit<T, Capacity, NumLanes = 1>`: template alias resolving to `mpmc_conduit<T, Capacity, NumLanes>`.

## 3. References

1. Thompson, Martin, et al. "The LMAX Architecture", LMAX Exchange, 2011.
