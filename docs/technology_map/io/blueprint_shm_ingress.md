# Blueprint: shm_ingress.hpp

**Header:** [`include/slabflux/io/shm_ingress.hpp`](../../../include/slabflux/io/shm_ingress.hpp)

## 1. Architectural Role
`shm_ingress` is a unidirectional shared-memory IPC reception node in `namespace slabflux::io`. It polls a `slabflux::bridge::shm_bridge<EventType, Capacity>` ring for available events without syscalls and dispatches bursts of up to 32 events directly into a `PipelineLogic` handler.

## 2. Core Components & API Quick-Reference

- **Class `alignas(64) shm_ingress<EventType, Capacity, PipelineLogic>`**:
  - **Constructor**:
    `shm_ingress(const std::string& shm_name, ipc_role role, PipelineLogic& logic)`
    Initializes `bridge::shm_bridge<EventType, Capacity>(shm_name, role)` and caches `wire_ = &bridge_.wire()`.
  - **`SLAB_HOT void poll() noexcept`**:
    1. Queries `wire->available_to_peek()`; returns immediately if `0`.
    2. Caps burst size at `32` (`burst_count = (available < 32) ? available : 32`).
    3. **Linear path** (`(wire->get_egress_cursor() & (Capacity - 1)) + burst_count <= Capacity`):
       - Obtains contiguous pointer `curr_ev = wire->get_peek_slot(0)`.
       - If `PipelineLogic` provides `on_vector_batch(curr_ev, burst_count)`, invokes it for the entire burst (incrementing `full_drop_count_ += burst_count` on `false`).
       - Otherwise unrolls up to 32 iterations (`#pragma GCC unroll 32`), prefetches `curr_ev + 3` (`_MM_HINT_T0`), computes `len` (`curr_ev->payload_length + 8` if `payload_length` exists, else `sizeof(EventType)`), and calls `logic_.on_raw_frame(*curr_ev, len)` (incrementing `full_drop_count_` on `false`).
    4. **Wrap path**: iterates `i` from `0` to `burst_count - 1` via `wire->get_peek_slot(i)` and calls `logic_.on_raw_frame(*ev, len)`.
    5. Calls `wire->consume_n(burst_count)` once per burst to advance the consumer cursor.

## 3. Integration & Constraints
- **Capacity Requirement**: `Capacity` must be a power of two (required by `spsc_ring_conduit` and `(Capacity - 1)` wrap check).
- **PipelineLogic Contract**: Must implement either `bool on_vector_batch(const EventType*, size_t)` or `bool on_raw_frame(const EventType&, size_t)`.
- **Drop Telemetry**: `full_drop_count_` is cache-line aligned (`alignas(64)`) and tracks events rejected (`false` return) by `PipelineLogic`; note that `wire->consume_n(burst_count)` still advances past rejected events.
- **Header & Dependencies**: [`include/slabflux/io/shm_ingress.hpp`](../../../include/slabflux/io/shm_ingress.hpp), [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp).
