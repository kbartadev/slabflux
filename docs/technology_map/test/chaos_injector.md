# SlabFlux Test: Chaos Injector ([`slabflux/test/chaos_injector.hpp`](../../../include/slabflux/test/chaos_injector.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Timing-dependent or random fault injection makes recovery and integrity failures non-reproducible, while naive instrumentation in hot paths introduces branch mispredictions and instruction-cache pollution that alter timing behavior during normal execution.
- **What It Is For & Where It Fits:** `slabflux::test::chaos_injector` provides deterministic, LSN-targeted fault injection (`evaluate(uint64_t current_lsn)`) guarded by an `[[unlikely]]` branch so nominal execution incurs only a single 64-bit comparison. It lives in `slabflux::test` to trigger reproducible failures at exact Logical Sequence Numbers when verifying recovery and integrity validation paths such as `integrity_validator`.

## 1. Architectural Overview
- **Namespace**: `slabflux::test`
- **Role in SlabFlux**: Deterministic failure testing utility for fault injection at exact Logical Sequence Numbers (LSNs), enabling reproducible verification of recovery and integrity validation paths (such as `integrity_validator`).
- **Execution & Memory Model**: Lightweight value-type class with inline hot-path evaluation. In the nominal (non-triggered) path, `evaluate()` performs a single 64-bit integer comparison marked `[[unlikely]]` so branch prediction and instruction cache locality are minimally impacted.
- **Concurrency Model**: Non-synchronized; intended for single-threaded deterministic test harnesses or thread-local test instrumentation.

## 2. Data Structures, Memory Layout & Alignment
`class chaos_injector` contains two private members:
- `uint64_t target_lsn_{0}`: The exact Logical Sequence Number at which the deterministic failure is triggered.
- `uint32_t failure_type_{0}`: Identifier specifying the category of failure to inject.

## 3. Algorithms, Concurrency & Invariants
- **Trigger Evaluation (`evaluate`)**:
  - Compares `current_lsn == target_lsn_` inside an `[[unlikely]]` branch.
  - On match, invokes the private `execute_failure()` method.
- **Failure Execution (`execute_failure`)**:
  - Logs `[CHAOS] Triggering deterministic failure at LSN <target_lsn_>` to `std::cout` and serves as the hook point for deterministic fault injection (e.g., memory block corruption / bit-flip logic).

## 4. Public API & Signatures
```cpp
namespace slabflux::test {
    class chaos_injector {
    public:
        inline void evaluate(uint64_t current_lsn);
    private:
        void execute_failure();
    };
}
```
- `evaluate(uint64_t current_lsn)`: Checks whether `current_lsn` matches `target_lsn_` (`[[unlikely]]`) and triggers `execute_failure()` if matched.

## 5. Internal Dependencies
None. (Uses `<iostream>` and `<cstdint>`.)
