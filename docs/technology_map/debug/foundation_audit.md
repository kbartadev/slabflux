# Foundation: Audit Logging ([`slabflux/debug/replay_validator.hpp`](../../../include/slabflux/debug/replay_validator.hpp))

> **Header status:** `include/slabflux/debug/replay_validator.hpp` is a **deprecated legacy prototype** guarded by `#if defined(SLABFLUX_ENABLE_LEGACY)`. It references removed headers (`slabflux/core/snapshot_engine.hpp`, `slabflux/core/journal_reader.hpp`, `slabflux/core/logic_engine.hpp`) and an undeclared `arbiter_` symbol.

## 1. Theoretical & Hardware Foundation
Deterministic state-machine architectures rely on an immutable, append-only event log (journal) combined with periodic state snapshots to achieve bit-exact post-mortem replay and auditability:

- **Deterministic Replay Invariant**: Given an identical initial state snapshot $S_0$ and a contiguous sequence of journaled inputs $[L_{\text{start}}, L_{\text{end}})$, re-executing the state machine must yield an identical state hash at every Log Sequence Number (LSN).
- **Hardware-Accelerated Integrity Tagging**: Computing state or record digests with hardware CRC32 instructions (via SSE4.2 `<nmmintrin.h>`) or lightweight non-cryptographic hashes enables fast per-event divergence detection without stalling replay throughput.

## 2. Grounding in Codebase
- [`include/slabflux/debug/replay_validator.hpp`](../../../include/slabflux/debug/replay_validator.hpp) (active only when `SLABFLUX_ENABLE_LEGACY` is defined):
  - Includes `<nmmintrin.h>` (SSE4.2) and removed legacy headers (`snapshot_engine.hpp`, `journal_reader.hpp`, `logic_engine.hpp`).
  - `slabflux::debug::replay_validator`: Holds references to `core::logic_engine&`, `core::journal_reader&`, and `core::snapshot_engine&`.
  - `validate_window(uint64_t start_lsn, uint64_t end_lsn)`: Restores initial state via `snapshot_mgr_.restore(engine_.get_state())`, iterates `current_lsn` from `start_lsn` to `end_lsn`, feeds `entry->payload` to `engine_.process_event(...)`, and compares `journal_.get_recorded_hash(start_lsn)` against `engine_.get_integrity_hash()`, signaling a critical fault on mismatch (via legacy `arbiter_.signal_fault(...)`).

## 3. References
1. **Kreps, J.** (2014). *The Log: What every software engineer should know about real-time data's unifying abstraction*. (Immutable audit trails and deterministic replay).
