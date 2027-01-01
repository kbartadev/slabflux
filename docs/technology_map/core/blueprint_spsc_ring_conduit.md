# Blueprint: spsc_ring_conduit.hpp

**Header:** [`include/slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)

## 1. Architectural Role
`spsc_ring_conduit` is a zero-allocation, lock-free Single-Producer Single-Consumer (SPSC) ring buffer that serves as the physical inter-thread transport wire in the runtime engine. It transfers pointers or trivially copyable items across core boundaries without heap allocation, while supporting two-phase zero-copy reservation, batched SIMD transfers, and local shadow cursors to minimize cross-core cache-coherency (MESI) traffic.

## 2. Core Components & API Quick-Reference
- **`template<typename T, size_t RequestedCapacity> class alignas(64) spsc_ring_conduit`** (`namespace slabflux::core`)
  - `Capacity = std::bit_ceil(RequestedCapacity)`, `MASK = Capacity - 1`, `ValueType = std::remove_pointer_t<T>`.
  - Non-copyable and non-assignable.
- **Ingress (Producer Path)**:
  - `bool try_push(const T& item) noexcept` — Non-blocking push; refreshes `cached_egress_cursor_` from `physical_egress_gate_` only when locally full.
  - `bool try_push(ValueType* item) noexcept` — Dereferencing overload when `!std::is_pointer_v<T>`.
  - `bool try_push(managed_data<ValueType, Pool>& item) noexcept` — Releases `managed_data` ownership into the ring on success.
  - `bool push(const T& item) noexcept` / `bool push(T* item) noexcept` / `bool push(managed_data<ValueType, Pool>& item) noexcept` — Blocking spin-wait variants using `_mm_pause()`.
  - `bool on_raw_frame(const T& item, int) noexcept` — `PipelineLogic` ingress hook for `fused_nexus_node` (forwards to `try_push`).
  - `size_t push_batch(const T* in_batch, size_t max_count) noexcept` — Batched push with AVX-512 / AVX2 vectorized copy when `std::is_trivially_copyable_v<T> && sizeof(T) == 8`.
  - **Two-Phase Zero-Copy Reservation**:
    - `T* reserve() noexcept` — Claims the next slot without advancing the published gate; prefetches the following slot. Returns `nullptr` if full.
    - `size_t reserve_batch_space(size_t max_count) noexcept` — Returns up to `max_count` available slots.
    - `T* get_reserved_slot(size_t offset) noexcept` / `T* reserve_at(size_t offset) noexcept` — Accesses slots at a burst offset (unchecked vs. capacity-checked).
    - `void commit_push() noexcept` / `void commit_n(size_t n) noexcept` — Advances `local_ingress_cursor_` and publishes `physical_ingress_gate_` (`std::memory_order_release`). (`commit()` is a deprecated alias for `commit_push()`.)
- **Egress (Consumer Path)**:
  - `bool try_pop(T& out_item) noexcept` — Non-blocking pop; issues `_mm_prefetch(..., _MM_HINT_T0)` when `T` is a pointer.
  - `T pop() noexcept` / `void pop(T& out_item) noexcept` — Blocking spin-wait pop using `_mm_pause()`.
  - `managed_data<ValueType, Pool> try_pop(Pool& pool) noexcept` / `pop(Pool& pool) noexcept` — Pool-integrated ownership transfer (`pop(Pool&)` requires `std::is_pointer_v<T>`).
  - `size_t pop_batch(T* out_batch, size_t max_count) noexcept` — Batched drain with AVX-512 / AVX2 vectorized copy for 8-byte trivially copyable `T`.
  - `bool is_data_available() noexcept` / `size_t available_to_peek() noexcept` — Horizon checks against `cached_ingress_cursor_`.
  - `const T* peek() noexcept` / `const T* peek_at(size_t offset) noexcept` / `const T* get_peek_slot(size_t offset) const noexcept` — Zero-copy lookahead.
  - `void consume() noexcept` / `void consume_n(size_t n) noexcept` / `void commit_pop() noexcept` — Advances `local_egress_cursor_` and publishes `physical_egress_gate_` (`std::memory_order_release`).
- **Cursors, Telemetry & Recovery**:
  - `size_t get_ingress_cursor() const noexcept` / `size_t get_egress_cursor() const noexcept`
  - `size_t occupancy() const noexcept` / `size_t approx_size() const noexcept` — Relaxed difference between physical gates.
  - `void invalidate_by_ptr(T target) noexcept` (`SLAB_HOT`) — Scans active occupancy range and nulls/zeroes matches using AVX-512 / AVX2 for 8-byte `T` (`std::bit_cast<int64_t>`), or scalar fallback.
  - `void attach_fault_reporter(void* arbiter, void (*fn)(void*, uint32_t)) noexcept` / `void on_conduit_full_drop() noexcept` — Reports `0xE62E55` (`EGRESS_SATURATED`) on drop.

## 3. Integration & Constraints
- **Cache-Line Isolation**: `ring_`, `local_ingress_cursor_`, `cached_egress_cursor_`, `physical_ingress_gate_`, `local_egress_cursor_`, `cached_ingress_cursor_`, and `physical_egress_gate_` are each `alignas(64)` to prevent false sharing.
- **Threading**: Strictly single-producer, single-consumer. Synchronizes via `std::memory_order_acquire` / `std::memory_order_release` on the physical gates.
- **Capacity**: Rounded up at compile time via `std::bit_ceil(RequestedCapacity)` for bitmask indexing.
- **Header**: [`include/slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp) (depends on [`hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp), [`scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)).
