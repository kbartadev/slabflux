# Blueprint: extends.hpp

## 1. Architectural Role

> **Note:** No standalone `include/slabflux/core/extends.hpp` header exists in the repository. This blueprint documents the compile-time parameterization, static layout contracts, and sink/serializer composition patterns grounded in the verified `slabflux::core` headers listed below.

Rather than relying on virtual inheritance or runtime polymorphism, `slabflux::core` composes behavior through template parameters, `consteval` structural layout assertions, and statically bound sink/serializer wrappers.

## 2. Core Components & API Quick-Reference
All symbols live in `namespace slabflux::core`:

- **Compile-Time Layout Contracts** ([`alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)):
  - `consteval size_t abs_diff(size_t a, size_t b)`
  - `struct layout_verifier`:
    - `template <size_t Offset> static consteval void enforce_cache_aligned()` — Asserts `Offset % 64 == 0`.
    - `template <size_t Offset1, size_t Offset2> static consteval void enforce_isolation()` — Asserts `abs_diff(Offset1, Offset2) >= 64`.
    - `template <size_t ActualOffset, size_t ExpectedOffset> static consteval void enforce_offset()` — Asserts `ActualOffset == ExpectedOffset`.
  - Macros: `SLAB_ENFORCE_OFFSET(Member, Offset, Type)`, `SLAB_ENFORCE_CACHE_ALIGNED(Member, Type)`, `SLAB_ENFORCE_ISOLATION(Member1, Member2, Type)`.
- **Static Sink & POD Serialization** ([`bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)):
  - `bound_sink<Pipeline, Event>`: wraps `Pipeline&` and exposes `handle(Event&)` / `handle(const Event&)` forwarding to `pipe_.dispatch(ev)`.
  - `trivial_serializer<Event>`: enforces `std::is_trivially_copyable_v<Event>` and provides `encode(const Event*)` / `decode(const uint8_t*, Event*)`.
- **Parameterized Flow Control & Queuing**:
  - `backpressure_valve<uint64_t BurstLimit = 4096, uint64_t RefillRate = 100>` ([`backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)) — `update()`, `refill(uint64_t)`, `try_ingest()`, `is_stalled()`.
  - `asymmetric_dispersion_queue<T, std::size_t CapacityRows = 256>` ([`asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)) — `push(T*)`, `pop()`.

## 3. Integration & Constraints
- **Compile-Time Verification**: `SLAB_ENFORCE_*` macros evaluate `__builtin_offsetof` inside `consteval` lambdas at compile time with zero runtime cost.
- **POD Invariant**: `trivial_serializer<Event>` rejects non-trivially-copyable types via `static_assert`.
- **Headers**:
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- **Sibling Docs**: [foundation_extends.md](foundation_extends.md)
