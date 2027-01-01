# Foundation: extends.hpp

## 1. Theoretical & Hardware Foundation

> **Note:** No standalone `include/slabflux/core/extends.hpp` header exists in the repository. This document grounds the compile-time policy composition, static verification, and type-extension patterns in the verified `core` headers listed below.

- **Compile-Time Policy Parameterization**: Template parameters (`CapacityRows`, `BurstLimit`, `RefillRate`, `Pipeline`, `Event`) specialize data structures at compile time without runtime configuration branches or virtual inheritance.
- **`consteval` Structural Contracts**: `layout_verifier` and `SLAB_ENFORCE_*` macros verify byte offsets and 64-byte cache-line isolation at compile time using `__builtin_offsetof` and `static_assert`.
- **POD Serialization & Sink Extension**: `trivial_serializer<Event>` enforces `std::is_trivially_copyable_v<Event>` via `static_assert` and provides zero-allocation `encode()` / `decode()` operations alongside `bound_sink<Pipeline, Event>`.

## 2. Grounding in Codebase

- **Verified Headers:**
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- **Verified Symbols:**
  - `slabflux::core::layout_verifier` (`enforce_cache_aligned`, `enforce_isolation`, `enforce_offset`), `abs_diff`, `SLAB_ENFORCE_OFFSET`, `SLAB_ENFORCE_CACHE_ALIGNED`, `SLAB_ENFORCE_ISOLATION`.
  - `slabflux::core::asymmetric_dispersion_queue<T, CapacityRows = 256>` (`push(T*)`, `pop()`).
  - `slabflux::core::backpressure_valve<BurstLimit = 4096, RefillRate = 100>` (`update()`, `refill()`, `try_ingest()`, `is_stalled()`).
  - `slabflux::core::bound_sink<Pipeline, Event>` and `slabflux::core::trivial_serializer<Event>`.

## 3. References

1. Alexandrescu, Andrei. "Modern C++ Design: Generic Programming and Design Patterns Applied", Addison-Wesley, 2001.
2. Vandevoorde, D., Josuttis, N.M., and Gregor, D. "C++ Templates: The Complete Guide", Addison-Wesley, 2017.
