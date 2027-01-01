# Foundation: Audit & Telemetry

## 1. Theoretical & Hardware Foundation
Deterministic auditability in a low-latency bridge requires every state transition to be associated with a monotonically increasing Log Sequence Number (LSN), durable journaling off the blocking path, and non-destructive state inspection:

- **Ordered Journal-First Ingress**: `authoritative_bridge::on_raw_frame` sequences each inbound frame with an LSN (`context.reserve_next()`), writes it to a pre-reserved journal slot (`journal.reserve_slot()` / `journal.commit_slot()`), executes deterministic state processing (`engine.process_input`), optionally scatters a state delta (`engine.compute_delta_since_last_sync()` / `broadcaster.scatter_delta`), and commits the LSN (`context.commit`).
- **LSN-Tagged State Snapshots**: Both `wide_state_slab` (`bridge_sync.hpp`) and `pulse_shared_state` (`engine_pulse.hpp`) store `last_lsn` alongside `positions` and `sequence` so diagnostic readers (`try_read_wide`) can correlate observed state with the exact transaction LSN.
- **Temporal Backtracking Ring**: `simd_ring_buffer` (`conduit_primitives.hpp`) maintains a fixed-size, cache-aligned ring of `simd_vector<Dim>` entries with a versioned `coordination_gate` and `peek_historical(size_t steps_back)` for deterministic lookback.

## 2. Grounding in Codebase
- **Headers**:
  - [`include/slabflux/bridge/authoritative_bridge.hpp`](../../../include/slabflux/bridge/authoritative_bridge.hpp)
  - [`include/slabflux/bridge/bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp)
  - [`include/slabflux/bridge/conduit_primitives.hpp`](../../../include/slabflux/bridge/conduit_primitives.hpp)
  - [`include/slabflux/bridge/engine_pulse.hpp`](../../../include/slabflux/bridge/engine_pulse.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::bridge::authoritative_bridge<Input, State, Context, Engine, Replicator, Journal>::on_raw_frame`.
  - `slabflux::bridge::wide_state_slab` (`sequence`, `positions[1024]`, `last_lsn`) and `bridge_base::try_read_wide`.
  - `slabflux::bridge::pulse_shared_state` (`sequence`, `last_lsn`, `positions[256]`) and `spsc_data_bridge::try_read_wide`.
  - `slabflux::conduit::simd_ring_buffer<Dim, ContextSize>` (`coordination_gate`, `active_elements`, `peek_historical`).

## 3. References
1. **Kleppmann, Martin**. (2017). *Designing Data-Intensive Applications*. O'Reilly Media.
2. **Fowler, Martin**. (2005). *Event Sourcing*. martinfowler.com.
