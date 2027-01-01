# Blueprint: Bridge Sync, Framing & Pulse Primitives

**Headers:**
- [`include/slabflux/bridge/authoritative_bridge.hpp`](../../../include/slabflux/bridge/authoritative_bridge.hpp)
- [`include/slabflux/bridge/bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp)
- [`include/slabflux/bridge/conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp)
- [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)

## 1. Architectural Role
These four headers form the `bridge` and `conduit` synchronization primitives that connect ingress I/O, durable journaling, LSN sequencing, and shared-state publication. They provide non-blocking frame ingestion with delta replication (`authoritative_bridge`), seqlock-protected wide-state publishing over SPSC/MPMC conduits (`bridge_sync`), compile-time signal multiplexing and ring buffering (`conduit_primitives`), and lightweight SPSC pulse sequencing (`engine_pulse`).

## 2. Core Components & API Quick-Reference
- **`slabflux::bridge::authoritative_bridge<Input, State, Context, Engine, Replicator, Journal>`** (`authoritative_bridge.hpp`):
  - `authoritative_bridge(Context& ctx, Journal& j, Engine& eng, Replicator& bc)`
  - `SL_SECTION_HOT SLAB_HOT void on_raw_frame(const Input& raw_input) noexcept` — Reserves a slot in `journal`, assigns `lsn = context.reserve_next()`, writes `frame->lsn` and `frame->payload`, calls `journal.commit_slot()`, runs `engine.process_input(frame->payload, lsn)`, conditionally calls `engine.compute_delta_since_last_sync()` and `broadcaster.scatter_delta(delta, lsn)` when `context.should_broadcast(lsn)` is true, and commits `context.commit(lsn)`.
- **`slabflux::bridge::bridge_sync.hpp`**:
  - `struct alignas(64) wide_state_slab`: `alignas(64) std::atomic<uint64_t> sequence{0}`, `alignas(64) float positions[1024]`, `alignas(64) std::atomic<uint64_t> last_lsn{0}`.
  - `bridge_base<ConduitType, InputType, NeedsSFence>`: allocates `wide_state_slab` on the local NUMA node via `core::hardware_topology::allocate_on_local_node`.
    - `bool try_read_wide(float* SLAB_RESTRICT out_positions, uint64_t& out_lsn) const noexcept` — Optimistic seqlock read (rejects odd `sequence`, fences with `_mm_lfence()`, copies 1024 floats via `_mm512_load_ps` / `_mm512_storeu_ps`, validates `sequence` unchanged).
    - `publish(const InputType& in, auto& logic, auto& context) noexcept` — Acquires even-to-odd `sequence` via CAS (with `_mm_pause()` backoff for 32 retries, then `slabflux::os::futex_wait`), invokes `logic.process(in, lsn, shared_state->positions)`, updates `last_lsn`, optionally runs `_mm_sfence()`, releases `sequence` (`seq + 2`), and calls `slabflux::os::futex_wake`.
  - Concrete bridges (`Size = 1024`): `spsc_data_bridge<T, Size>` (`NeedsSFence = true`), `mpmc_data_bridge<T, Size>` (`NeedsSFence = false`), `spsc_event_bridge<T, Size>` (`NeedsSFence = true`, takes `Pool&`, recycles `T*` via `Pool::deleter_fn`), `mpmc_event_bridge<T, Size>` (`NeedsSFence = false`, takes `Pool&`). Each exposes `send`, `try_send`, `consume`, and `consume_one`.
- **`slabflux::conduit` (`conduit_primitives.hpp`)**:
  - `operator|` overloads for `std::optional<T>` and `const T&` pipeline composition.
  - `signal_multiplexer<Subsystems...>`: `broadcast(const Signal&)` fans out to `system.process_signal(signal)` across a `std::tuple<Subsystems&...>` via `std::apply`.
  - `struct alignas(64) simd_ring_buffer<size_t Dim, size_t ContextSize>` (power-of-2 `ContextSize`): `alignas(64) mutable std::array<simd_vector<Dim>, ContextSize> memory_ring`, `coordination_gate` (`[32-bit Version | 32-bit Index]` CAS), `process_signal(const simd_vector<Dim>&)` (returns evicted `simd_vector<Dim>` when full, or `std::nullopt`), `peek_historical(size_t steps_back)`.
- **`slabflux::bridge` (`engine_pulse.hpp`)**:
  - `struct alignas(64) pulse_shared_state`: `std::atomic<uint64_t> sequence{1}`, `std::atomic<uint64_t> last_lsn{0}`, `float positions[256]{0.0f}`.
  - `class pulse_execution_context`: `uint64_t reserve_next() noexcept`.
  - `template <typename InputType, size_t RingCapacity = 128> class spsc_data_bridge`: `get_shared_state()`, `bool send(const InputType&)`, `void consume(LogicProcessor&, pulse_execution_context&)`, `bool try_read_wide(float*, uint64_t&) const`.

## 3. Integration & Constraints
- **Header Collision Note**: Both `bridge_sync.hpp` and `engine_pulse.hpp` define `slabflux::bridge::spsc_data_bridge`; do not include both in the same translation unit without disambiguation.
- **SIMD Requirements**: `bridge_sync.hpp` requires AVX-512F (`_mm512_load_ps` / `_mm512_storeu_ps`) for `try_read_wide`, and `out_positions` must point to at least 1024 floats (`positions[1024]`).
- **Headers & Related Docs**:
  - Headers: [`authoritative_bridge.hpp`](../../../include/slabflux/bridge/authoritative_bridge.hpp), [`bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp), [`conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp), [`engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)
  - Component & Foundation: [`authoritative_bridge.md`](authoritative_bridge.md), [`bridge_sync.md`](bridge_sync.md), [`conduit_primitives.md`](conduit_primitives.md), [`engine_pulse.md`](engine_pulse.md), [`verification.md`](verification.md), [`verification_foundation.md`](verification_foundation.md)
