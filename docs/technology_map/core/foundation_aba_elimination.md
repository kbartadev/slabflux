# Foundation: ABA Problem Elimination

## 1. Theoretical & Hardware Foundation
In lock-free concurrent data structures that rely on Compare-And-Swap (CAS), the ABA problem occurs when a thread reads value `A` from a shared location, gets preempted while other threads change the location to `B` and back to `A`, and then observes `A` again—causing its CAS to succeed despite intervening structural mutations.

The core primitives in `slabflux::core` avoid classic pointer-reclamation ABA hazards through structural invariants:
- **Bipartite Slot State Machines (`nullptr` vs. `T*`)**: In `asymmetric_dispersion_queue`, slots hold `std::atomic<T*>` with only two valid transitions: `nullptr -> T*` (performed by producers via `compare_exchange_strong`) and `T* -> nullptr` (performed exclusively by the single consumer via `store(nullptr, std::memory_order_release)`). Because there are no linked-list `next` pointers or shared head/tail cursors, and producers never overwrite a non-null pointer, a producer's CAS from `nullptr` cannot mistake an occupied slot for an empty one.
- **Monotonic / Bounded Scalar Updates**: In `backpressure_valve`, `refill()` performs a `compare_exchange_weak` loop on an `int64_t` token budget clamped to `BurstLimit`, where any concurrent change to `tokens_` simply recomputes `desired = std::min<int64_t>(BurstLimit, expected + gain)`.

## 2. Grounding in Codebase
- **Headers**:
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::asymmetric_dispersion_queue<T, CapacityRows>`: `push()` transitions `nullptr -> payload` via `compare_exchange_strong(..., std::memory_order_release, std::memory_order_relaxed)`; `pop()` transitions `item -> nullptr` via `load(std::memory_order_acquire)` and `store(nullptr, std::memory_order_release)`.
  - `slabflux::core::backpressure_valve<BurstLimit, RefillRate>`: `refill()` updates `tokens_` via `compare_exchange_weak(expected, desired, std::memory_order_relaxed)` clamped to `BurstLimit`.
  - `slabflux::core::layout_verifier`: `enforce_cache_aligned`, `enforce_isolation`, `enforce_offset` verify at compile time that concurrent members do not share cache lines.
  - `slabflux::core::bound_sink<Pipeline, Event>` and `slabflux::core::trivial_serializer<Event>`: forward events by reference/value and copy trivially copyable POD payloads without heap pointer recycling.

## 3. References
1. Michael, Maged M., and Scott, Michael L. "Simple, Fast, and Practical Non-Blocking and Blocking Concurrent Queue Algorithms", 1996.
2. Herlihy, Maurice, and Shavit, Nir. "The Art of Multiprocessor Programming", Morgan Kaufmann, 2008.
