# Blueprint: Audit & Telemetry Architecture

**Headers:** [`include/slabflux/bridge/authoritative_bridge.hpp`](../../../include/slabflux/bridge/authoritative_bridge.hpp), [`include/slabflux/bridge/bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp), [`include/slabflux/bridge/conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp), [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)

## 1. Architectural Role
Across the `bridge` subsystem, state integrity, sequence ordering, and diagnostic observability are enforced inline without separate out-of-band telemetry sinks. Each bridge primitive tracks execution progress via monotonic Log Sequence Numbers (LSNs), seqlock generation counters, or versioned CAS gates so readers and downstream replicators can observe consistent state without stalling the hot path.

## 2. Core Components & API Quick-Reference

### Authoritative LSN & Delta Replication (`authoritative_bridge.hpp`)
- **`slabflux::bridge::authoritative_bridge<Input, State, Context, Engine, Replicator, Journal>`**:
  - `on_raw_frame(const Input& raw_input) noexcept` (`SL_SECTION_HOT SLAB_HOT`):
    1. Reserves an `io_uring` slot via `journal.reserve_slot()`.
    2. Assigns a monotonic LSN via `context.reserve_next()`, writes `frame->lsn` and `frame->payload`, and calls `journal.commit_slot()`.
    3. Executes `engine.process_input(frame->payload, lsn)`.
    4. If `context.should_broadcast(lsn)`, computes `engine.compute_delta_since_last_sync()` and calls `broadcaster.scatter_delta(delta, lsn)`.
    5. Marks the LSN processed via `context.commit(lsn)`.

### Seqlock Snapshot Observation (`bridge_sync.hpp`)
- **`slabflux::bridge::wide_state_slab`** (`alignas(64)`): Holds `alignas(64) std::atomic<uint64_t> sequence{0}`, `alignas(64) float positions[1024]`, and `alignas(64) std::atomic<uint64_t> last_lsn{0}`.
- **`bridge_base::try_read_wide(float* SLAB_RESTRICT out_positions, uint64_t& out_lsn) const noexcept`**:
  - Rejects odd `sequence` values (write in progress), brackets 64x `_mm512_load_ps` / `_mm512_storeu_ps` copies with `SLAB_COMPILER_BARRIER()` + `_mm_lfence()`, reads `last_lsn` (`memory_order_relaxed`), and returns `true` only if `sequence.load(memory_order_acquire)` matches `s1`.

### Versioned Ring Gate & Temporal Peek (`conduit_primitives.hpp`)
- **`slabflux::conduit::simd_ring_buffer<Dim, ContextSize>`** (`alignas(64)`):
  - `coordination_gate` (`std::atomic<uint64_t>`) packs `[32-bit Version | 32-bit Index]` to coordinate concurrent `process_signal` writes.
  - `active_elements` (`std::atomic<size_t>`) tracks ring occupancy.
  - `peek_historical(size_t steps_back) const noexcept` inspects historical `simd_vector<Dim>` entries relative to the current index.

### Pulse Sequencing & Diagnostic Readout (`engine_pulse.hpp`)
- **`slabflux::bridge::pulse_shared_state`** (`alignas(64)`): `std::atomic<uint64_t> sequence{1}`, `std::atomic<uint64_t> last_lsn{0}`, `float positions[256]{0.0f}`.
- **`slabflux::bridge::pulse_execution_context::reserve_next() noexcept`**: Atomically increments `sequence_clock` (`memory_order_relaxed`).
- **`spsc_data_bridge::try_read_wide(float* dest_positions, uint64_t& out_lsn) const noexcept`**: Reads `state.last_lsn` (`memory_order_acquire`) and copies `state.positions` (`256` floats) for validation/diagnostics.

## 3. Integration & Constraints
- **Symbol Collision**: Both `bridge_sync.hpp` and `engine_pulse.hpp` define `slabflux::bridge::spsc_data_bridge`; do not include both headers in the same translation unit.
- **NUMA Allocation**: `bridge_base` allocates `wide_state_slab` via `core::hardware_topology::allocate_on_local_node(sizeof(wide_state_slab))`.
- **Headers**: [`authoritative_bridge.hpp`](../../../include/slabflux/bridge/authoritative_bridge.hpp), [`bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp), [`conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp), [`engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)
- **Related Docs**: [foundation_audit.md](foundation_audit.md), [authoritative_bridge.md](authoritative_bridge.md), [bridge_sync.md](bridge_sync.md), [conduit_primitives.md](conduit_primitives.md), [engine_pulse.md](engine_pulse.md)
