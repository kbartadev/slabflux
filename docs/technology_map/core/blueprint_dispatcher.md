# Blueprint: dispatcher.hpp

## 1. Architectural Role

> **Note:** No standalone `include/slabflux/core/dispatcher.hpp` header exists in the repository. This blueprint grounds the core event-dispatch, sink-adaptation, backpressure, queue-transport, and layout-verification primitives in the verified `slabflux::core` headers listed below.

Together, these headers provide the static sink adapter that forwards events into a `pipeline`, the token-bucket admission gate for flow control, the lock-free MPSC dispersion queue for cross-thread transport, and `consteval` memory-layout enforcement for hot-path structures.

## 2. Core Components & API Quick-Reference
All symbols live in `namespace slabflux::core`:

- **`bound_sink<Pipeline, Event>` & `trivial_serializer<Event>`** ([`bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)):
  - `explicit bound_sink(Pipeline& p)`
  - `void handle(Event& ev)` / `void handle(const Event& ev)` — Forwards directly to `pipe_.dispatch(ev)`.
  - `trivial_serializer<Event>`: `static_assert(std::is_trivially_copyable_v<Event>)`; provides `static std::pair<const uint8_t*, std::size_t> encode(const Event* ev)` and `static void decode(const uint8_t* data, Event* out)`.
- **`backpressure_valve<uint64_t BurstLimit = 4096, uint64_t RefillRate = 100>`** ([`backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)):
  - `alignas(64)` class with `alignas(64) std::atomic<int64_t> tokens_` and `alignas(64) std::atomic<uint64_t> last_tsc_`.
  - `explicit backpressure_valve(uint64_t initial_tokens = BurstLimit) noexcept`
  - `SLAB_FORCE_INLINE void update(uint64_t current, uint64_t committed) noexcept`
  - `SLAB_FORCE_INLINE void refill(uint64_t current_tsc) noexcept` — Adds `(delta * RefillRate) / 1000000ULL` tokens capped at `BurstLimit`.
  - `[[nodiscard]] SLAB_FORCE_INLINE bool try_ingest() noexcept`
  - `[[nodiscard]] inline bool is_stalled() const noexcept`
- **`asymmetric_dispersion_queue<T, std::size_t CapacityRows = 256>`** ([`asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)):
  - Lock-free bounded MPSC pointer queue organized as `CapacityRows` `alignas(CACHE_LINE_SIZE)` `cache_row`s of `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)` slots.
  - `bool push(T* payload) noexcept` — Wait-free dispersive scan using thread-local `p_row`/`p_col` and `compare_exchange_strong` (`memory_order_release` / `memory_order_relaxed`).
  - `T* pop() noexcept` — Single-consumer scan using `load(memory_order_acquire)` and zero-CAS `store(nullptr, memory_order_release)`.
- **`layout_verifier` & Alignment Macros** ([`alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)):
  - `consteval size_t abs_diff(size_t a, size_t b)`
  - `layout_verifier::enforce_cache_aligned<Offset>()`, `enforce_isolation<Offset1, Offset2>()`, `enforce_offset<ActualOffset, ExpectedOffset>()`
  - Macros: `SLAB_ENFORCE_OFFSET(Member, Offset, Type)`, `SLAB_ENFORCE_CACHE_ALIGNED(Member, Type)`, `SLAB_ENFORCE_ISOLATION(Member1, Member2, Type)`.

## 3. Integration & Constraints
- **Cache-Line Isolation**: `backpressure_valve` isolates `tokens_` and `last_tsc_` on 64-byte boundaries; `asymmetric_dispersion_queue` aligns every `cache_row` to `CACHE_LINE_SIZE`; `layout_verifier` enforces 64-byte alignment and isolation at compile time.
- **Single-Consumer Invariant**: `asymmetric_dispersion_queue::pop()` relies on a single consumer thread (non-atomic `c_row_`, `c_col_`).
- **Headers**:
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- **Sibling Docs**: [dispatcher.md](dispatcher.md), [foundation_dispatcher.md](foundation_dispatcher.md)
