# Foundation: Core Compute & Metaprogramming

## 1. Theoretical & Hardware Foundation
Core compute primitives in `slabflux::core` shift structural validation, parameterization, and dispatch from runtime checks to C++20 compile-time evaluation:

- **Consteval Layout Verification**: Evaluating `abs_diff` and offset predicates in `consteval` functions ensures that cache-line alignment (`Offset % 64 == 0`), member isolation (`abs_diff(Offset1, Offset2) >= 64`), and exact byte offsets are verified at compile time with zero runtime cost.
- **Template Parameterized Policies**: Parameterizing queue dimensions (`CapacityRows`), flow-control limits (`BurstLimit`, `RefillRate`), and pipeline/event types (`bound_sink<Pipeline, Event>`, `trivial_serializer<Event>`) enables inlining (`SLAB_FORCE_INLINE`) and constant folding of fixed-point arithmetic and stride bounds.
- **Concept / Trait Constraints**: Enforcing `std::is_trivially_copyable_v<Event>` at compile time guarantees safe raw-memory encoding and decoding.

## 2. Grounding in Codebase
- **Headers**:
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::abs_diff(size_t, size_t)` (`consteval`) and `slabflux::core::layout_verifier` (`enforce_cache_aligned`, `enforce_isolation`, `enforce_offset`), along with `SLAB_ENFORCE_OFFSET`, `SLAB_ENFORCE_CACHE_ALIGNED`, `SLAB_ENFORCE_ISOLATION`.
  - `slabflux::core::asymmetric_dispersion_queue<T, CapacityRows = 256>`: compile-time `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)` and `ROWS = CapacityRows`.
  - `slabflux::core::backpressure_valve<BurstLimit = 4096, RefillRate = 100>`: template-parameterized token bucket with `SLAB_FORCE_INLINE` methods (`update`, `refill`, `try_ingest`).
  - `slabflux::core::bound_sink<Pipeline, Event>` and `slabflux::core::trivial_serializer<Event>`: static-dispatch sink and POD serializer (`static_assert(std::is_trivially_copyable_v<Event>)`).

## 3. References
1. Alexandrescu, Andrei. "Modern C++ Design: Generic Programming and Design Patterns Applied", Addison-Wesley, 2001.
2. Vandevoorde, D., Josuttis, N.M., and Gregor, D. "C++ Templates: The Complete Guide", Addison-Wesley, 2017.
3. Kahn, Arthur B. "Topological sorting of large networks", Communications of the ACM, 1962.
