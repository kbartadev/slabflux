# Foundation: Test Simulation

## 1. Theoretical & Hardware Foundation
Deterministic systems cannot rely solely on stochastic, wall-clock-based fault injection to reproduce edge-case failures: if a fault depends on thread scheduling or physical time, failing runs cannot be reliably replayed.

The `test` subsystem grounds fault injection in **Logical Sequence Numbers (LSNs)**. By gating failure triggers on exact logical progress (`current_lsn == target_lsn_`) with an `[[unlikely]]` branch hint, `chaos_injector` keeps normal hot-path evaluation minimal while allowing deterministic reproduction of corruption or failure scenarios at an exact causal point in the event stream.

## 2. Grounding in Codebase
- [`include/slabflux/test/chaos_injector.hpp`](../../../include/slabflux/test/chaos_injector.hpp):
  - `class chaos_injector` (in `namespace slabflux::test`):
    - Tracks `uint64_t target_lsn_{0}` and `uint32_t failure_type_{0}`.
    - `inline void evaluate(uint64_t current_lsn)`: Checks `if (current_lsn == target_lsn_) [[unlikely]]` and invokes `execute_failure()`.
    - `void execute_failure()`: Logs the deterministic failure trigger at `target_lsn_` (hook for targeted memory/integrity fault injection).

## 3. References
1. **Bounimova, E., Godefroid, P., & Molnar, D.** (2013). *Billions and billions of constraints: Whitebox fuzz testing in production*. ICSE. (Deterministic fault-reproduction and bounds testing).
