# SlabFlux COMPUTE: Temporal Guard ([`slabflux/compute/temporal_guard.hpp`](../../../include/slabflux/compute/temporal_guard.hpp))

## 1. Architectural Overview
External OS watchdog timers and background health-check threads depend on non-deterministic OS scheduling and wall-clock interrupts, which cannot reproduce cycle-accurate timing violations during deterministic journal replay.

In `slabflux::compute`, `temporal_guard` provides in-band physical time budget enforcement on the `simd_engine` tick path, replacing non-deterministic external watchdogs. Driven by the tick's `current_tsc` (sourced from hardware in live mode or from the immutable journal during replay), it measures the elapsed CPU Time Stamp Counter (TSC) cycles since the previous tick against `cycle_budget_` and routes violations deterministically to `security::semiotic_tapestry` and `rte::error_arbiter`. Because `current_tsc` comes from the immutable journal during replay, execution stalls and budget violations reproduce identically in live execution and replay.

## 2. Data Structures & Memory Layout
- `class temporal_guard`:
  - `uint64_t last_tsc_{ 0 };` — Last observed TSC value (`0` denotes the uninitialized initial state).
  - `const uint64_t cycle_budget_;` — Immutable maximum permitted cycle delta between consecutive ticks (e.g., `3,000,000` cycles for 1 ms at 3 GHz).
  - Layout: Two `uint64_t` members (16 bytes total, 8-byte aligned).

## 3. Algorithms & Invariants
1. **First-Tick Initialization:**
   - When `last_tsc_ == 0` (checked with `SL_EXPECT_FALSE(last_tsc_ != 0)`), no delta comparison is performed; `last_tsc_` is initialized to `current_tsc`.
2. **Budget Evaluation (`evaluate_tick`):**
   - Computes `const uint64_t delta = current_tsc - last_tsc_;`.
   - If `SL_EXPECT_FALSE(delta > cycle_budget_)`:
     - If `tapestry != nullptr`: calls `tapestry->engrave_anomaly(0xDE, current_lsn);`.
     - If `arbiter != nullptr`: calls `arbiter->record_error(rte::error_domain::compute, 0xDEAD71C5, rte::error_severity::fatal, current_lsn);`.
     - If both `tapestry` and `arbiter` are `nullptr`: enters an infinite `while(true) _mm_pause();` loop (Structural Oblivion fallback).
   - Unconditionally updates `last_tsc_ = current_tsc;` before returning.
3. **Convenience Overload:**
   - A 3-argument overload forwards `(current_tsc, current_lsn, nullptr, arbiter)` so callers routing solely to `rte::error_arbiter` do not need to pass `nullptr` for `semiotic_tapestry`.
   - Both overloads are marked `SLAB_HOT` and `noexcept`.

## 4. Public API & Signatures
```cpp
namespace slabflux::compute {
    class temporal_guard {
    public:
        explicit temporal_guard(uint64_t budget);

        template <size_t ArbiterCapacity = 1024>
        SLAB_HOT void evaluate_tick(
            uint64_t current_tsc,
            uint64_t current_lsn,
            const security::semiotic_tapestry* tapestry = nullptr,
            rte::error_arbiter<ArbiterCapacity>* arbiter = nullptr) noexcept;

        template <size_t ArbiterCapacity = 1024>
        SLAB_HOT void evaluate_tick(
            uint64_t current_tsc,
            uint64_t current_lsn,
            rte::error_arbiter<ArbiterCapacity>* arbiter) noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
- [`slabflux/rte/error_arbiter.hpp`](../../../include/slabflux/rte/error_arbiter.hpp)
