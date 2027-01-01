# Blueprint: Lock-Free Queueing, Backpressure & Layout Verification

**Headers:**
- [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
- [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
- [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
- [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)

## 1. Architectural Role
These four `core` headers provide structural safety and contention avoidance across concurrent producer/consumer pipelines: compile-time cache-line layout assertions (`alignment_checks.hpp`), a wait-free MPSC matrix queue that avoids CAS retry loops and ABA slot overwrite hazards (`asymmetric_dispersion_queue.hpp`), a hardware-TSC token-bucket flow-control valve (`backpressure_valve.hpp`), and a typed pipeline sink with POD serialization (`bound_sink.hpp`).

## 2. Core Components & API Quick-Reference
- **`slabflux::core::layout_verifier`** (`alignment_checks.hpp`):
  - `consteval size_t abs_diff(size_t a, size_t b)`
  - `enforce_cache_aligned<Offset>()` (`Offset % 64 == 0`), `enforce_isolation<Offset1, Offset2>()` (`abs_diff >= 64`), `enforce_offset<ActualOffset, ExpectedOffset>()`.
  - Macros: `SLAB_ENFORCE_OFFSET(Member, Offset, Type)`, `SLAB_ENFORCE_CACHE_ALIGNED(Member, Type)`, `SLAB_ENFORCE_ISOLATION(Member1, Member2, Type)`.
- **`slabflux::core::asymmetric_dispersion_queue<T, CapacityRows = 256>`** (`asymmetric_dispersion_queue.hpp`):
  - Organizes `ROWS = CapacityRows` cache-line-aligned rows (`struct alignas(CACHE_LINE_SIZE) cache_row`), each holding `COLS = CACHE_LINE_SIZE / sizeof(std::atomic<T*>)` pointer slots initialized to `nullptr`.
  - `bool push(T* payload) noexcept` — Uses `thread_local` `p_row` (seeded via hashed `std::this_thread::get_id()`) and `p_col` to scan for an empty (`nullptr`) slot with a single `compare_exchange_strong(expected_empty, payload, memory_order_release, memory_order_relaxed)` per cell (no CAS loop on contended slots), returning `false` if all `ROWS * COLS` cells are occupied.
  - `T* pop() noexcept` — Single-consumer scan across `c_row_`, `c_col_` using `load(memory_order_acquire)` and zero-CAS `store(nullptr, memory_order_release)`. Because producers only claim `nullptr` cells and never overwrite non-null slots, slot reclamation is free of ABA overwrites.
- **`slabflux::core::backpressure_valve<uint64_t BurstLimit = 4096, uint64_t RefillRate = 100>`** (`alignas(64)`, `backpressure_valve.hpp`):
  - Cache-line-isolated `std::atomic<int64_t> tokens_` and `std::atomic<uint64_t> last_tsc_`.
  - `explicit backpressure_valve(uint64_t initial_tokens = BurstLimit) noexcept`
  - `SLAB_FORCE_INLINE void update(uint64_t current, uint64_t committed) noexcept` — Sets `tokens_` to `runtime_threshold_ - (current - committed)`.
  - `SLAB_FORCE_INLINE void refill(uint64_t current_tsc) noexcept` — Adds `(delta * RefillRate) / 1000000ULL` tokens capped at `BurstLimit` via CAS loop.
  - `[[nodiscard]] SLAB_FORCE_INLINE bool try_ingest() noexcept` — Checks `tokens_ > 0` and decrements via `fetch_sub(1, memory_order_relaxed)`.
  - `[[nodiscard]] inline bool is_stalled() const noexcept` — Returns `tokens_.load(memory_order_relaxed) <= 0`.
- **`slabflux::core::bound_sink<Pipeline, Event>` & `trivial_serializer<Event>`** (`bound_sink.hpp`):
  - `bound_sink`: `explicit bound_sink(Pipeline& p)`, `handle(Event&)`, `handle(const Event&)` (forwards to `pipe_.dispatch(ev)`).
  - `trivial_serializer`: requires `std::is_trivially_copyable_v<Event>`, provides `encode(const Event*) -> std::pair<const uint8_t*, std::size_t>` and `decode(const uint8_t*, Event*)`.

## 3. Integration & Constraints
- **MPSC Topology**: `asymmetric_dispersion_queue` supports multiple concurrent producers calling `push`, but strictly **one** consumer calling `pop()`; concurrent `pop()` calls would race on `c_row_` / `c_col_`. Pushing `nullptr` as `payload` is invalid because `nullptr` is the empty-slot sentinel.
- **Non-Copyable Queue**: `asymmetric_dispersion_queue` deletes copy construction and copy assignment.
- **Headers & Related Docs**:
  - Headers: [`alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp), [`asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp), [`backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp), [`bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
  - Component & Foundation: [`foundation_aba_elimination.md`](foundation_aba_elimination.md), [`asymmetric_dispersion_queue.md`](asymmetric_dispersion_queue.md), [`bound_sink.md`](bound_sink.md)
