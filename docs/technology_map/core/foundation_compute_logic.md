# Foundation: Branchless Scaling Logic

## 1. Theoretical & Hardware Foundation
Scaling ingestion and compute pipelines across cores without OS scheduling jitter requires deterministic, hardware-pegged flow control and contention-free handoff:

- **TSC-Pegged Fixed-Point Rate Limiting**: Measuring elapsed hardware timestamp counter (TSC) ticks and computing token refills with integer fixed-point arithmetic (`(delta * RefillRate) / 1000000ULL`) keeps rate limiting GPR-local and independent of OS timers.
- **Lock-Free Token Consumption & Stalling**: Evaluating `tokens_ <= 0` and decrementing via `fetch_sub(1, std::memory_order_relaxed)` allows producers to shed or backpressure load without mutexes, while `is_stalled()` exposes a boolean status for pipeline gating.
- **Dispersed Multi-Producer Handoff**: Thread-local row/column cursors seeded by hashed `std::thread::id` spread concurrent producers across cache-line-isolated rows, scaling throughput without a central contended tail pointer.

## 2. Grounding in Codebase
- **Headers**:
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::backpressure_valve<BurstLimit = 4096, RefillRate = 100>`:
    - `refill(uint64_t current_tsc)`: computes `gain = (delta * RefillRate) / 1000000ULL` and updates `tokens_` via `compare_exchange_weak` clamped to `BurstLimit`.
    - `try_ingest()`: checks `tokens_ <= 0` and decrements via `fetch_sub(1, std::memory_order_relaxed)`.
    - `update(uint64_t current, uint64_t committed)`: updates `tokens_` from `runtime_threshold_ - lag`.
    - `is_stalled()`: returns `tokens_.load(std::memory_order_relaxed) <= 0`.
  - `slabflux::core::asymmetric_dispersion_queue<T, CapacityRows>`: scales multi-producer `push()` across `ROWS` cache-line-aligned `cache_row` entries using `producer_seed()`.
  - `slabflux::core::layout_verifier`: verifies cache-line alignment and isolation at compile time.
  - `slabflux::core::bound_sink<Pipeline, Event>` and `slabflux::core::trivial_serializer<Event>`: connect pipeline sinks and POD event encoding/decoding.

## 3. References
1. Intel Corporation. "Intel® Intrinsics Guide" (AVX2/AVX-512 FMA).
2. Rosenthal, Casey, et al. "Chaos Engineering", O'Reilly Media, 2017.
3. Fog, Agner. "Instruction tables", Technical University of Denmark, 2024.
