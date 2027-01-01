# Foundation: Trivial Serializer & Core Bounds ([`slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp))

> **Header status:** `slabflux/core/trivial_serializer.hpp` does not exist as a standalone header; `trivial_serializer<Event>` is implemented in [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp).

## 1. Theoretical & Hardware Foundation
In deterministic, low-latency pipelines, dynamic serialization frameworks (schema-driven codecs, heap-allocated buffers, and per-field branching) introduce allocator jitter and unpredictable instruction-cache pressure. Zero-copy structural serialization treats Plain Old Data (POD) / trivially copyable C++ structs as their own wire or buffer representation:

- **Trivial Copyability (`std::is_trivially_copyable_v<T>`)**: Guarantees that an object's value representation is fully contained in its contiguous `sizeof(T)` byte footprint and can be copied safely with `std::memcpy` without invoking user-defined constructors, destructors, or vtable pointers.
- **Zero-Copy Egress & Bounded Copy Ingress**: Returning a `{ptr, size}` span/pair for contiguous events avoids intermediate encoding buffers on the hot path, while `std::memcpy` on fixed-size trivially copyable structs compiles down to register/SIMD loads and stores without branching.
- **Compile-Time Layout & Flow-Control Invariants**: Within `slabflux::core`, trivial serialization is paired with compile-time offset/cache-line verification (`layout_verifier`), cache-line-isolated multi-producer single-consumer dispersion (`asymmetric_dispersion_queue`), and cycle-pegged token-bucket flow control (`backpressure_valve`).

## 2. Grounding in Codebase
- [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp):
  - `slabflux::core::trivial_serializer<Event>`: Enforces `static_assert(std::is_trivially_copyable_v<Event>, "Event must be POD")`. Provides `encode(const Event* ev)` returning `std::pair<const uint8_t*, std::size_t>` (`{ reinterpret_cast<const uint8_t*>(ev), sizeof(Event) }`) and `decode(const uint8_t* data, Event* out)` via `std::memcpy(out, data, sizeof(Event))`.
  - `slabflux::core::bound_sink<Pipeline, Event>`: Boundary adapter forwarding `handle(Event&)` and `handle(const Event&)` to `pipe_.dispatch(ev)`.
- Related `slabflux::core` foundation headers:
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp): `layout_verifier` (`enforce_cache_aligned`, `enforce_isolation`, `enforce_offset`) and `SLAB_ENFORCE_OFFSET`, `SLAB_ENFORCE_CACHE_ALIGNED`, `SLAB_ENFORCE_ISOLATION` macros for 64-byte cache-line invariants.
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp): `asymmetric_dispersion_queue<T, CapacityRows>` using `alignas(CACHE_LINE_SIZE)` `cache_row` entries, `compare_exchange_strong` (`memory_order_release` / `relaxed`) on `push`, and zero-CAS `load(acquire)` / `store(nullptr, release)` on `pop`.
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp): `backpressure_valve<BurstLimit, RefillRate>` (`alignas(64)`) with `alignas(64)` `tokens_` and `last_tsc_` atomics for `try_ingest()`, `refill(uint64_t current_tsc)`, `update(uint64_t current, uint64_t committed)`, and `is_stalled()`.

## 3. References
1. **Varghese, G.** (2004). *Network Algorithmics*. (Data marshalling overhead in high-speed networking).
2. **Ousterhout, J. K.** (1990). *Why aren't operating systems getting faster as fast as hardware?* USENIX. (Serialization and OS overhead impacts on throughput).
3. **Vandevoorde, D., & Josuttis, N. M.** (2002). *C++ Templates: The Complete Guide*. (Compile-time type-trait enforcement).
