# SlabFlux DEBUG: Replay Validator ([`slabflux/debug/replay_validator.hpp`](../../../include/slabflux/debug/replay_validator.hpp))

## 1. Architectural Overview
Namespace: `slabflux::debug`

Diagnosing non-determinism or state divergence in distributed state machines requires reproducing exact historical execution windows, where ad-hoc logging or manual debugging cannot verify bit-level state parity across large event sequences. `replay_validator` is a **deprecated legacy prototype** guarded by `#if defined(SLABFLUX_ENABLE_LEGACY)` that addresses this by restoring a baseline snapshot via `snapshot_engine`, replaying a `[start_lsn, end_lsn)` log sequence number window from `journal_reader` through `core::logic_engine`, and comparing integrity hashes.

> **Deprecation Notice:** The header explicitly marks itself `@deprecated` because it references removed headers (`slabflux/core/snapshot_engine.hpp`, `slabflux/core/journal_reader.hpp`, `slabflux/core/logic_engine.hpp`) and uses undeclared symbols (`arbiter_`, `fault_severity::CRITICAL`). Engineers should not use it in new code and should define `SLABFLUX_ENABLE_LEGACY` only when porting legacy validation logic.

## 2. Data Structures & Memory Layout
- `class replay_validator`:
  - `core::logic_engine& engine_;` — Non-owning reference to the execution engine under test.
  - `core::journal_reader& journal_;` — Non-owning reference to the historical event journal.
  - `core::snapshot_engine& snapshot_mgr_;` — Non-owning reference to the state snapshot manager.

## 3. Algorithms & Invariants
`validate_window(uint64_t start_lsn, uint64_t end_lsn)`:
1. Restores initial state via `snapshot_mgr_.restore(engine_.get_state())`.
2. Iterates `current_lsn` from `start_lsn` while `current_lsn < end_lsn`:
   - Retrieves `auto* entry = journal_.get_entry(current_lsn);`; breaks out of the loop if `entry` is null.
   - Reads `entry->recorded_state_hash` (stored in local `uint64_t original_hash`).
   - Replays the event via `engine_.process_event(entry->payload)`.
   - Compares `uint32_t expected_hash = journal_.get_recorded_hash(start_lsn)` against `uint32_t actual_hash = engine_.get_integrity_hash()`.
   - On mismatch (`expected_hash != actual_hash`), calls `arbiter_.signal_fault(start_lsn, 0xBAAD_57A7, fault_severity::CRITICAL)` (undeclared in this prototype).
   - Advances `current_lsn++`.
3. Returns `true`.

## 4. Public API & Signatures
```cpp
#if defined(SLABFLUX_ENABLE_LEGACY)
namespace slabflux::debug {
    class replay_validator {
    public:
        replay_validator(
            core::logic_engine& e,
            core::journal_reader& j,
            core::snapshot_engine& s);

        bool validate_window(uint64_t start_lsn, uint64_t end_lsn);
    };
}
#endif
```

## 5. Internal Dependencies
Active only when `SLABFLUX_ENABLE_LEGACY` is defined:
- [`slabflux/core/snapshot_engine.hpp`](../../../include/slabflux/core/snapshot_engine.hpp)
- `slabflux/core/journal_reader.hpp` (removed legacy header)
- `slabflux/core/logic_engine.hpp` (removed legacy header)
