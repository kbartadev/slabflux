# Blueprint: spsc_conduit.hpp

**Header:** [`include/slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)

## 1. Architectural Role
Wait-free, single-producer single-consumer (SPSC) ring buffer for trivially copyable (`ConduitElement`) payloads and raw pointers. Uses cache-line-isolated producer/consumer state and shadow cursors to minimize cross-core RFO traffic and atomic synchronization overhead.

## 2. Core Components & API Quick-Reference
- **Concept `ConduitElement<T>`** (`namespace slabflux::core`): Requires `std::is_trivially_copyable_v<T>`.
- **Class `spsc_conduit<T, RequestedSize>`** (`alignas(64)`):
  - `Size = std::bit_ceil(std::max<size_t>(RequestedSize, 2))`, `Mask = Size - 1`.
  - **Ingress (Producer)**:
    - `try_push(const T& item)`, `try_push(T* item)`, `try_push(managed_data<value_type_pod, Pool>&)` — Non-blocking; returns `false` when full.
    - `push(...)` — Blocking spin using `_mm_pause()`.
    - `push_batch(const T* in_batch, size_t max_count)` — Vectorized (AVX-512/AVX2 for 8-byte `T`) batch enqueue.
    - `on_raw_frame(const T& item, int)` — Pipeline ingress adapter delegating to `try_push(item)`.
  - **Egress (Consumer)**:
    - `try_pop(T& out_item)`, `try_pop(Pool& pool) -> managed_data<value_type_pod, Pool>` — Non-blocking.
    - `pop(T&)`, `pop()`, `pop(Pool&)` — Blocking spin using `_mm_pause()`.
    - `pop_batch(T* out_batch, size_t max_count)` — Vectorized (AVX-512/AVX2 for 8-byte `T`) batch drain.
    - `peek() -> T*`, `consume()`, `revert_batch(const T* batch, size_t count)`.
  - **Recovery & Monitoring**:
    - `invalidate_by_ptr(T target)` — Linear scan (AVX-512/AVX2 for 8-byte `T`) zeroing matching slots.
    - `occupancy()` / `approx_size()`, `attach_fault_reporter(...)`, `on_conduit_full_drop()`.

## 3. Integration & Constraints
- **Cache-Line Isolation**: `buffer_`, producer state (`local_ingress_cursor_`, `physical_ingress_gate_`, `cached_egress_cursor_`), and consumer state (`local_egress_cursor_`, `physical_egress_gate_`, `cached_ingress_cursor_`) are each `alignas(64)`.
- **Memory Ordering**: Shadow cursors avoid reading shared atomics on every operation; `physical_ingress_gate_` and `physical_egress_gate_` use `acquire`/`release` semantics.
- **SPSC Contract**: Strictly one producer thread and one consumer thread; `Size` is rounded up to the next power of 2 (minimum 2).
- **Header**: [`include/slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
