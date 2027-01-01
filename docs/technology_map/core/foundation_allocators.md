# Foundation: Conduits & Memory Arenas

## 1. Theoretical & Hardware Foundation
Deterministic low-latency systems avoid dynamic heap allocation (`malloc`/`new`) on the hot path because allocator locks, page faults, and metadata fragmentation introduce unbounded tail latency. Instead, data movement and storage rely on pre-sized, cache-line-aligned structures:

- **Fixed-Capacity Cache-Line Tiling**: Bounding queue and buffer storage at compile time (`CapacityRows`) and aligning rows to `CACHE_LINE_SIZE` (`alignas(CACHE_LINE_SIZE)`) eliminates heap allocation during `push`/`pop` and prevents false sharing across CPU cores.
- **Compile-Time Layout Verification**: Enforcing 64-byte alignment and inter-member cache-line isolation at compile time (`consteval` / `static_assert`) guarantees that hot atomic fields (`tokens_`, `last_tsc_`, matrix rows) occupy distinct cache lines.
- **Zero-Copy POD Serialization & Reference Conduits**: Restricting transported events to trivially copyable types (`std::is_trivially_copyable_v<Event>`) allows raw byte-span encoding (`encode`) and `std::memcpy` decoding (`decode`) without heap-allocated serialization buffers.

## 2. Grounding in Codebase
- **Headers**:
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::layout_verifier`: `enforce_cache_aligned<Offset>()`, `enforce_isolation<Offset1, Offset2>()`, `enforce_offset<ActualOffset, ExpectedOffset>()` (plus macros `SLAB_ENFORCE_OFFSET`, `SLAB_ENFORCE_CACHE_ALIGNED`, `SLAB_ENFORCE_ISOLATION`).
  - `slabflux::core::asymmetric_dispersion_queue<T, CapacityRows>`: statically embeds `cache_row matrix_[ROWS]` (`alignas(CACHE_LINE_SIZE)`, `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)`) with no dynamic allocation.
  - `slabflux::core::backpressure_valve<BurstLimit, RefillRate>`: `alignas(64)` class with `alignas(64)` `tokens_` and `last_tsc_` members.
  - `slabflux::core::bound_sink<Pipeline, Event>` and `slabflux::core::trivial_serializer<Event>`: `bound_sink::handle()` dispatches directly to `Pipeline& pipe_`; `trivial_serializer` enforces `std::is_trivially_copyable_v<Event>` for `encode()` / `decode()`.

## 3. References
1. Fraser, Keir. "Practical Lock-Freedom", University of Cambridge Computer Laboratory, 2004.
2. Thompson, Martin, et al. "The LMAX Architecture", LMAX Exchange, 2011.
3. Lameter, Christoph. "NUMA (Non-Uniform Memory Access): An Overview", ACM Queue, 2004.
