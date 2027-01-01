# Blueprint: Deterministic Core Primitives & Branch-Minimized Dispatch

**Headers:**
- [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
- [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
- [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
- [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)

## 1. Architectural Role
These four `core` headers minimize hot-path branching and pipeline stalls by shifting structural validation to compile time (`alignment_checks.hpp`), replacing modulo arithmetic and CAS retry loops with linear index wrapping and spatial matrix dispersion (`asymmetric_dispersion_queue.hpp`), gating ingress with predicted hardware-TSC token buckets (`backpressure_valve.hpp`), and binding event sinks statically (`bound_sink.hpp`).

## 2. Core Components & API Quick-Reference
- **`alignment_checks.hpp` (`slabflux::core`)**:
  - `layout_verifier`: `consteval` checks `enforce_cache_aligned<Offset>()`, `enforce_isolation<Offset1, Offset2>()`, `enforce_offset<ActualOffset, ExpectedOffset>()` (zero runtime overhead).
  - Macros: `SLAB_ENFORCE_OFFSET`, `SLAB_ENFORCE_CACHE_ALIGNED`, `SLAB_ENFORCE_ISOLATION`.
- **`asymmetric_dispersion_queue<T, CapacityRows = 256>`** (`asymmetric_dispersion_queue.hpp`):
  - `ROWS = CapacityRows`, `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)`, each row `alignas(CACHE_LINE_SIZE)`.
  - `bool push(T* payload) noexcept` — Scans columns with modulo-free wrap (`if (col >= COLS) col -= COLS`) and single-shot `compare_exchange_strong`, advancing to the next cache-line row on contention.
  - `T* pop() noexcept` — Single-consumer scan with `load(memory_order_acquire)` and zero-CAS `store(nullptr, memory_order_release)`.
- **`backpressure_valve<BurstLimit = 4096, RefillRate = 100>`** (`alignas(64)`, `backpressure_valve.hpp`):
  - `explicit backpressure_valve(uint64_t initial_tokens = BurstLimit) noexcept`
  - `update(uint64_t current, uint64_t committed) noexcept`, `refill(uint64_t current_tsc) noexcept`, `bool try_ingest() noexcept`, `bool is_stalled() const noexcept` (uses `SL_EXPECT_TRUE` / `SL_EXPECT_FALSE` / `SL_UNLIKELY` branch hints).
- **`bound_sink<Pipeline, Event>` & `trivial_serializer<Event>`** (`bound_sink.hpp`):
  - `bound_sink`: forwards `handle(Event&)` and `handle(const Event&)` directly to `pipe_.dispatch(ev)`.
  - `trivial_serializer`: requires `std::is_trivially_copyable_v<Event>`; provides `encode` and `decode`.

## 3. Integration & Constraints
- **MPSC Contract**: `asymmetric_dispersion_queue` requires a single consumer thread for `pop()` and non-null `payload` pointers on `push()`.
- **Integer-Only Refill**: `backpressure_valve::refill` uses integer fixed-point arithmetic `(delta * RefillRate) / 1000000ULL` with no floating-point state.
- **Headers & Related Docs**:
  - Headers: [`alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp), [`asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp), [`backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp), [`bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
  - Component & Foundation: [`branchless_engine.md`](branchless_engine.md), [`foundation_branchless_engine.md`](foundation_branchless_engine.md), [`blueprint_aba_elimination.md`](blueprint_aba_elimination.md)
