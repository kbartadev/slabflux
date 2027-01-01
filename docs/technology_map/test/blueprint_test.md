# Blueprint: Test Simulation

## 1. Architectural Role
Provides deterministic fault-injection scaffolding for `slabflux::test`, enabling tests to trigger a failure at an exact logical sequence number (`LSN`) rather than relying on non-deterministic timing.

## 2. Core Components & API Quick-Reference

### `chaos_injector`
**Header:** [`chaos_injector.hpp`](../../../include/slabflux/test/chaos_injector.hpp)

- `class chaos_injector` (in `namespace slabflux::test`):
  - Private state: `uint64_t target_lsn_{0}` and `uint32_t failure_type_{0}`.
  - `inline void evaluate(uint64_t current_lsn)`: Checks `current_lsn == target_lsn_` (annotated `[[unlikely]]`) and invokes `execute_failure()` when matched.
  - `execute_failure()` (private): Logs `[CHAOS] Triggering deterministic failure at LSN <target_lsn_>` to `std::cout` (scaffold for deterministic bit-flip / fault-injection logic).

## 3. Integration & Constraints
- **Current Scaffold Scope**: `target_lsn_` and `failure_type_` are currently default-initialized to `0` with no public setter or constructor parameters defined in `chaos_injector.hpp`; `execute_failure()` currently logs the trigger event rather than mutating a target buffer directly.
- **Headers & Sibling Docs**:
  - Header: [`chaos_injector.hpp`](../../../include/slabflux/test/chaos_injector.hpp)
  - Sibling Docs: [Test Index](test.index.md), [Test Foundation](foundation_test.md), [Chaos Injector](chaos_injector.md)
