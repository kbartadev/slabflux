# Foundation: engine_pulse.hpp

**Header:** [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)

## 1. Theoretical & Hardware Foundation
`engine_pulse.hpp` implements a deterministic, allocation-free SPSC data bridge and monotonic sequencing clock:

- **Monotonic Logical Clock**: `pulse_execution_context` maintains `std::atomic<uint64_t> sequence_clock{1}` and issues strictly increasing LSNs via `reserve_next()` (`fetch_add(1, std::memory_order_relaxed)`).
- **Bounded Lock-Free SPSC Ring**: `spsc_data_bridge<InputType, RingCapacity = 128>` uses `write_head` and `read_head` (`std::atomic<uint64_t>`) with acquire/release ordering to synchronize producer (`send`) and consumer (`consume`) without locks or dynamic memory allocation. Backpressure is enforced when `(current_w - current_r) >= RingCapacity`.
- **Cache-Aligned Shared State & Compiler Barrier**: `pulse_shared_state` (`alignas(64)`) groups `sequence`, `last_lsn`, and `positions[256]`. In `consume()`, `state.sequence` is incremented with `std::memory_order_release` and a compiler barrier (`asm volatile("" ::: "memory")`) before `processor.process(item, assigned_lsn, state.positions)` runs; `state.last_lsn` is published with `std::memory_order_release` after `read_head` is updated.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::bridge::pulse_shared_state` (`alignas(64)`): `sequence`, `last_lsn`, `positions[256]`.
  - `slabflux::bridge::pulse_execution_context`: `reserve_next()`.
  - `slabflux::bridge::spsc_data_bridge<InputType, RingCapacity = 128>`: `get_shared_state()`, `send(const InputType&)`, `consume(LogicProcessor&, pulse_execution_context&)`, `try_read_wide(float*, uint64_t&)`.

## 3. References
1. **Lamport, Leslie**. (1978). *Time, Clocks, and the Ordering of Events in a Distributed System*. Communications of the ACM.
2. **Thompson, Martin, et al.** (2011). *The LMAX Architecture*. LMAX Exchange.
