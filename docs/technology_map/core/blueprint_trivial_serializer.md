# SlabFlux Core: Boundary & Flow Control (`trivial_serializer`, `bound_sink`, `backpressure_valve`, `asymmetric_dispersion_queue`, `alignment_checks`)

**Headers:** [`alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp), [`asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp), [`backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp), [`bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)

## 1. Architectural Role
These `slabflux::core` primitives form the boundary, flow-control, lock-free queuing, and compile-time layout verification layer around the deterministic hot path:
- **Zero-copy POD serialization & pipeline binding** (`bound_sink.hpp`): adapts pipeline dispatchers to external sinks and serializes trivially copyable events without heap allocation or branching.
- **Cycle-based ingestion throttling** (`backpressure_valve.hpp`): enforces token-bucket flow control pegged to hardware TSC ticks.
- **Wait-free MPSC transport** (`asymmetric_dispersion_queue.hpp`): disperses multiple producers across cache-line-isolated rows for a single consumer without CAS loops.
- **Compile-time layout invariants** (`alignment_checks.hpp`): verifies 64-byte cache-line alignment, member isolation, and exact byte offsets via `consteval`.

## 2. Core Components & API Quick-Reference

### `bound_sink.hpp` (`slabflux::core`)
- `template<typename Pipeline, typename Event> class bound_sink`:
  - `explicit bound_sink(Pipeline& p)`
  - `void handle(Event& ev)` / `void handle(const Event& ev)` — forwards directly to `pipe_.dispatch(ev)`.
- `template<typename Event> struct trivial_serializer`:
  - Enforces `static_assert(std::is_trivially_copyable_v<Event>, "Event must be POD")`.
  - `static std::pair<const uint8_t*, std::size_t> encode(const Event* ev)` — returns `{ reinterpret_cast<const uint8_t*>(ev), sizeof(Event) }`.
  - `static void decode(const uint8_t* data, Event* out)` — copies `sizeof(Event)` bytes via `std::memcpy`.

### `backpressure_valve.hpp` (`slabflux::core`)
- `template <uint64_t BurstLimit = 4096, uint64_t RefillRate = 100> class alignas(64) backpressure_valve`:
  - `explicit backpressure_valve(uint64_t initial_tokens = BurstLimit) noexcept` — initializes `tokens_` clamped to `BurstLimit` and stores `runtime_threshold_`.
  - `void update(uint64_t current, uint64_t committed) noexcept` — sets `tokens_` to `runtime_threshold_ - (current - committed)`.
  - `void refill(uint64_t current_tsc) noexcept` — computes `gain = ((current_tsc - last_tsc_) * RefillRate) / 1000000ULL` and atomically adds up to `BurstLimit`.
  - `[[nodiscard]] bool try_ingest() noexcept` — returns `false` if `tokens_ <= 0`, otherwise atomically decrements via `fetch_sub(1)` and checks `> 0`.
  - `[[nodiscard]] bool is_stalled() const noexcept` — returns `tokens_.load(std::memory_order_relaxed) <= 0`.

### `asymmetric_dispersion_queue.hpp` (`slabflux::core`)
- `template <typename T, std::size_t CapacityRows = 256> class asymmetric_dispersion_queue`:
  - Non-copyable bounded MPSC pointer queue; each row `cache_row` is `alignas(CACHE_LINE_SIZE)` with `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)` slots.
  - `bool push(T* payload) noexcept` — wait-free bounded push; uses a `thread_local` row seeded from `std::this_thread::get_id()` and scans slots with single-attempt `compare_exchange_strong` (`memory_order_release`/`relaxed`), advancing rows on contention. Returns `false` if full.
  - `T* pop() noexcept` — single-consumer, zero-CAS pop; scans from `c_row_`/`c_col_` with `load(std::memory_order_acquire)` and clears consumed slots with `store(nullptr, std::memory_order_release)`. Returns `nullptr` if empty.

### `alignment_checks.hpp` (`slabflux::core`)
- `consteval size_t abs_diff(size_t a, size_t b)`
- `struct layout_verifier`:
  - `template <size_t Offset> static consteval void enforce_cache_aligned()` — asserts `Offset % 64 == 0`.
  - `template <size_t Offset1, size_t Offset2> static consteval void enforce_isolation()` — asserts `abs_diff(Offset1, Offset2) >= 64`.
  - `template <size_t ActualOffset, size_t ExpectedOffset> static consteval void enforce_offset()` — asserts `ActualOffset == ExpectedOffset`.
- Macros: `SLAB_ENFORCE_OFFSET(Member, Offset, Type)`, `SLAB_ENFORCE_CACHE_ALIGNED(Member, Type)`, `SLAB_ENFORCE_ISOLATION(Member1, Member2, Type)`.

## 3. Integration & Constraints
- **Memory & Alignment**: `trivial_serializer` performs raw byte copies without endian conversion or framing headers; both endpoints must share ABI layout and endianness. `backpressure_valve` cache-line-isolates `tokens_` and `last_tsc_` (`alignas(64)`). `asymmetric_dispersion_queue` isolates each row to `CACHE_LINE_SIZE`.
- **Threading**: `asymmetric_dispersion_queue::pop()` is strictly single-consumer; `push()` is safe for concurrent producers.
- **Headers & Sibling Docs**:
  - [`alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp) ([`asymmetric_dispersion_queue.md`](./asymmetric_dispersion_queue.md), [`asymmetric_dispersion_queue_foundation.md`](./asymmetric_dispersion_queue_foundation.md))
  - [`backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp) ([`bound_sink.md`](./bound_sink.md), [`trivial_serializer.md`](./trivial_serializer.md), [`trivial_serializer_foundation.md`](./trivial_serializer_foundation.md))
