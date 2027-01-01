# Blueprint: engine_pulse.hpp

**Header:** [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)

## 1. Architectural Role
`engine_pulse.hpp` implements a self-contained, zero-allocation SPSC ring-buffer dispatch chassis (`spsc_data_bridge`) with monotonic Log Sequence Number (LSN) generation (`pulse_execution_context`) and cache-aligned shared state (`pulse_shared_state`).

## 2. Core Components & API Quick-Reference

### `slabflux::bridge::pulse_shared_state`
- `alignas(64)` struct:
  - `std::atomic<uint64_t> sequence{1}` — Internal monotonic sequence ticket counter.
  - `std::atomic<uint64_t> last_lsn{0}` — Globally visible processed transaction marker.
  - `float positions[256]{0.0f}` — Spatial tracking array.

### `slabflux::bridge::pulse_execution_context`
- `SLAB_FORCE_INLINE uint64_t reserve_next() noexcept` — Increments `sequence_clock` (initialized to `1`) via `fetch_add(1, std::memory_order_relaxed)`.

### `slabflux::bridge::spsc_data_bridge<InputType, RingCapacity = 128>`
- **State**: `pulse_shared_state state`, `alignas(64) InputType ring_buffer[RingCapacity]{}`, `std::atomic<uint64_t> write_head{0}`, `std::atomic<uint64_t> read_head{0}`.
- **Methods**:
  - `[[nodiscard]] SLAB_FORCE_INLINE pulse_shared_state& get_shared_state() noexcept`
  - `SLAB_FORCE_INLINE bool send(const InputType& data) noexcept` — Enqueues `data` at `current_w % RingCapacity`; returns `false` if `(current_w - current_r) >= RingCapacity`.
  - `template <typename LogicProcessor> SLAB_HOT void consume(LogicProcessor& processor, pulse_execution_context& ctx) noexcept` — Drains all available items under one `assigned_lsn = ctx.reserve_next()`, increments `state.sequence`, issues `asm volatile("" ::: "memory")`, calls `processor.process(item, assigned_lsn, state.positions)` per item, advances `read_head`, and stores `state.last_lsn` with `memory_order_release`.
  - `SLAB_FORCE_INLINE bool try_read_wide(float* dest_positions, uint64_t& out_lsn) const noexcept` — Loads `state.last_lsn` (`memory_order_acquire`) and copies 256 floats via `std::copy`.

## 3. Integration & Constraints
- **SPSC Contract**: `send()` and `consume()` assume a single producer and a single consumer.
- **No Seqlock on `try_read_wide`**: Unlike `bridge_sync.hpp`, `try_read_wide` here copies `256` floats directly without a sequence-parity retry loop.
- **Symbol Collision**: `slabflux::bridge::spsc_data_bridge` is also defined in `bridge_sync.hpp` with a different template signature; do not include both headers in the same translation unit.
- **Header**: [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)
- **Related Docs**: [engine_pulse.md](engine_pulse.md), [engine_pulse_foundation.md](engine_pulse_foundation.md), [foundation_engine_pulse.md](foundation_engine_pulse.md), [engine_pulse_bridge.md](engine_pulse_bridge.md)
