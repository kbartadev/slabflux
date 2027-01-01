# Blueprint: Audit & Replay Validator

**Header:** [`include/slabflux/debug/replay_validator.hpp`](../../../include/slabflux/debug/replay_validator.hpp)

## 1. Architectural Role
Provides the legacy `slabflux::debug::replay_validator` prototype for deterministic post-mortem / journal replay verification. It is currently **deprecated** and gated behind `#if defined(SLABFLUX_ENABLE_LEGACY)`.

## 2. Core Components & API Quick-Reference
Defined in `namespace slabflux::debug` when `SLABFLUX_ENABLE_LEGACY` is defined:
- `class replay_validator`:
  - `replay_validator(core::logic_engine& e, core::journal_reader& j, core::snapshot_engine& s)`
  - `bool validate_window(uint64_t start_lsn, uint64_t end_lsn)` — restores initial state via `snapshot_mgr_.restore(engine_.get_state())`, iterates `current_lsn` from `start_lsn` to `end_lsn`, feeds `entry->payload` into `engine_.process_event(...)`, and compares `journal_.get_recorded_hash(start_lsn)` against `engine_.get_integrity_hash()` (invoking `arbiter_.signal_fault(start_lsn, 0xBAAD_57A7, fault_severity::CRITICAL)` on mismatch).

## 3. Integration & Constraints
- **Deprecated / Non-Building by Default**: References removed headers (`slabflux/core/snapshot_engine.hpp`, `slabflux/core/journal_reader.hpp`, `slabflux/core/logic_engine.hpp`) and an undeclared member `arbiter_`. Only enable `SLABFLUX_ENABLE_LEGACY` when porting legacy replay code.
- **Headers & Sibling Docs**: [`replay_validator.hpp`](../../../include/slabflux/debug/replay_validator.hpp), [`replay_validator.md`](./replay_validator.md), [`foundation_audit.md`](./foundation_audit.md), [`debug.index.md`](./debug.index.md).
