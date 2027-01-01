# Deterministic Exit ([`exit.hpp`](../../../include/slabflux/rte/exit.hpp))

## 1. Architectural Overview
Standard C++ teardown using `std::cout`, `printf`, or destructors triggered from signal handlers or panic paths can deadlock on internal `FILE*` or stdio mutexes, allocate memory, or leave persistent journals and state snapshots out of sync.

In `slabflux::rte`, `exit` is a stateless shutdown coordinator with `noexcept` static methods that performs deterministic, async-signal-safe system teardown. Invoked via `exit::execute(journal, sm)`, it bypasses standard C/C++ buffered stdio locks by writing console diagnostics directly through POSIX `::write(STDOUT_FILENO, ...)`, seals the `io::durable_journal`, and triggers a final bit-exact snapshot through `compute::snapshot_manager`. Use `rte::exit::execute()` on clean shutdowns, panic paths, or signal-safe termination paths where buffered stdio must be bypassed and journal/snapshot ordering must be preserved.

## 2. Data Structures, Memory Layout & Alignment
- `class exit` — Stateless class with no member fields or custom alignment requirements.

## 3. Algorithms, Concurrency & Invariants
- **Async-Signal-Safe Logging (`safe_print`)**:
  - Writes `std::string_view` bytes directly to `STDOUT_FILENO` via `::write(STDOUT_FILENO, msg.data(), msg.size())`, discarding the return value with `[[maybe_unused]]`.
- **Ordered Deterministic Shutdown (`execute`)**:
  1. Emits `"[SYSTEM] Initiating Shutdown...\n"` via `safe_print`.
  2. Calls `journal.seal()` to flush and close the `io::durable_journal<EventType, JournalSizeBytes>`.
  3. Calls `sm.take_snapshot()` to capture the final bit-exact snapshot via `compute::snapshot_manager<StateLogic>`.
  4. Emits `"[SYSTEM] Exit clean. Determinism preserved.\n"` via `safe_print`.
- **Invariants**: `EventType` must satisfy the `core::POD` concept required by `io::durable_journal`.

## 4. Public API & Signatures
- `class exit`
  - `template <core::POD EventType, size_t JournalSizeBytes, typename StateLogic> static void execute(io::durable_journal<EventType, JournalSizeBytes>& journal, compute::snapshot_manager<StateLogic>& sm) noexcept`
    - **Parameters**: `journal` — active durable journal to seal; `sm` — snapshot manager used to persist the final state snapshot.
    - **Exception Guarantee**: `noexcept`.

## 5. Internal Dependencies
- [`slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
- [`slabflux/compute/snapshot_engine.hpp`](../../../include/slabflux/compute/snapshot_engine.hpp)
