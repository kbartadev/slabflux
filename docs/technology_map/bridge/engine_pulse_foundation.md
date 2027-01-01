# Foundation: Engine Pulse ([`slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp))

## 1. Theoretical & Hardware Foundation
`engine_pulse.hpp` provides a single-producer, single-consumer (SPSC) lock-free ring buffer paired with monotonic Log Sequence Number (LSN) generation and zero heap allocation:

- **SPSC Ring-Buffer Synchronization**: `spsc_data_bridge` separates `write_head` and `read_head` (`std::atomic<uint64_t>`). The producer (`send`) loads `write_head` with `std::memory_order_relaxed` and `read_head` with `std::memory_order_acquire`, checks `(current_w - current_r) >= RingCapacity` for backpressure, writes into `ring_buffer[current_w % RingCapacity]`, and publishes `write_head` with `std::memory_order_release`. The consumer (`consume`) mirrors this with `read_head` (`relaxed` load / `release` store) and `write_head` (`acquire` load).
- **Monotonic LSN Sequencing**: `pulse_execution_context::reserve_next()` advances `sequence_clock` via `fetch_add(1, std::memory_order_relaxed)` to assign a monotonically increasing LSN per consumed batch.
- **Compiler Memory Serialization & Acquire/Release Visibility**: In `consume()`, `state.sequence` is incremented with `std::memory_order_release` followed by a compiler memory barrier (`asm volatile("" ::: "memory")`) before iterating through queued items and calling `processor.process(item, assigned_lsn, state.positions)`. After advancing `read_head`, `state.last_lsn` is stored with `std::memory_order_release` so observers reading via `try_read_wide()` (`std::memory_order_acquire`) observe the updated marker.
- **Cache-Line Alignment**: `pulse_shared_state` and `ring_buffer` are marked `alignas(64)` to align with 64-byte cache lines.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::bridge::pulse_shared_state` (`struct alignas(64)`): `std::atomic<uint64_t> sequence{1}`, `std::atomic<uint64_t> last_lsn{0}`, `float positions[256]{0.0f}`.
  - `slabflux::bridge::pulse_execution_context`: `sequence_clock{1}` and `reserve_next()`.
  - `slabflux::bridge::spsc_data_bridge<InputType, RingCapacity = 128>`:
    - `get_shared_state()`, `send(const InputType&)`, `consume(LogicProcessor&, pulse_execution_context&)`, `try_read_wide(float* dest_positions, uint64_t& out_lsn)`.

## 3. References
1. **Fowler, M.** (2011). *The LMAX Architecture*. (Mechanical sympathy and sequence-based ring buffers).
2. **McKenney, P. E.** (2017). *Is Parallel Programming Hard, And, If So, What Can You Do About It?* (Acquire/release memory ordering and compiler barriers).
3. **Herlihy, M., & Shavit, N.** (2008). *The Art of Multiprocessor Programming*. Morgan Kaufmann. (Lock-free SPSC ring-buffer progress).
