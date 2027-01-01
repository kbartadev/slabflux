# Foundation: dispatcher.hpp

## 1. Theoretical & Hardware Foundation

> **Note:** No standalone `include/slabflux/core/dispatcher.hpp` header exists in the repository. This document grounds the event-dispatch, sink-adaptation, backpressure, and queue-transport primitives in the verified `core` headers listed below.

- **Static Sink Adaptation**: `bound_sink` binds a `Pipeline` reference and `Event` type at compile time, forwarding `handle(Event&)` / `handle(const Event&)` directly to `pipe_.dispatch(ev)` without runtime polymorphism.
- **Token-Bucket Admission Control**: `backpressure_valve` gates event ingestion using an atomic token budget (`tokens_`) refilled from hardware TSC deltas (`refill(current_tsc)`), with `tokens_` and `last_tsc_` isolated on separate 64-byte cache lines.
- **Lock-Free Dispersive Transport**: `asymmetric_dispersion_queue` distributes concurrent producers across 64-byte `cache_row`s (`compare_exchange_strong` with `memory_order_release` / `memory_order_relaxed`) while a single consumer drains with `memory_order_acquire` loads and zero-CAS `memory_order_release` `nullptr` stores.
- **Compile-Time Layout Verification**: `layout_verifier` (`consteval`) enforces 64-byte alignment and inter-member cache-line isolation at compile time.

## 2. Grounding in Codebase

- **Verified Headers:**
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- **Verified Symbols:**
  - `slabflux::core::bound_sink<Pipeline, Event>` (`handle(Event&)`, `handle(const Event&)`) and `slabflux::core::trivial_serializer<Event>` (`encode()`, `decode()`).
  - `slabflux::core::backpressure_valve<BurstLimit = 4096, RefillRate = 100>` (`update()`, `refill()`, `try_ingest()`, `is_stalled()`).
  - `slabflux::core::asymmetric_dispersion_queue<T, CapacityRows = 256>` (`push(T*)`, `pop()`).
  - `slabflux::core::layout_verifier` (`enforce_cache_aligned`, `enforce_isolation`, `enforce_offset`), `SLAB_ENFORCE_OFFSET`, `SLAB_ENFORCE_CACHE_ALIGNED`, `SLAB_ENFORCE_ISOLATION`.

## 3. References

1. Alexandrescu, Andrei. "Modern C++ Design: Generic Programming and Design Patterns Applied", Addison-Wesley, 2001.
2. Kahn, Arthur B. "Topological sorting of large networks", Communications of the ACM, 1962.
