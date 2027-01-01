# SlabFlux Management: Management Nanoscope ([`management_nanoscope.hpp`](../../../include/slabflux/mgmt/management_nanoscope.hpp))

## 1. Architectural Overview
Polling or logging diagnostics directly on a hot compute thread—or relying on OS `sleep` calls and shared locks—introduces cache-line bouncing, syscall jitter, and Linux CFS scheduler priority penalties on latency-critical cores. Additionally, reading hardware MSRs without deduplication repeatedly fires stale alerts because MSRs do not clear on read.

Within `slabflux::mgmt`, `nanoscope` (`monitor_health`) serves as SlabFlux's out-of-band, cold-path (`SLAB_COLD`) health observer ("System Nanoscope") for supervising a live node's fault and anomaly streams without touching hot-path cache lines. Running on a separate, non-isolated thread, it polls software faults from `rte::error_arbiter` and hardware LBR/silicon anomalies from `security::panoptic_reticle` on a `_mm_pause()` / `__rdtsc()`-bounded ~10 ms interval, deduplicating MSR alerts by `lsn`, printing diagnostics to `std::cout` / `std::cerr`, and halting on fatal panic or silicon divergence (`0xDE`, `0x0D`).

## 2. Data Structures, Memory Layout & Alignment

### `nanoscope` Class
Stateless observer class containing the templated `monitor_health` loop.
- **Observed Types:**
  - `rte::error_arbiter<ArbiterCapacity>*` (default `ArbiterCapacity = 1024`)
  - `rte::error_record` (`lsn`, `code`, `severity`)
  - `const security::panoptic_reticle*`

## 3. Algorithms, Concurrency & Invariants
1. **Software Fault Polling (`arbiter`):**
   - If `arbiter != nullptr`, checks `arbiter->has_panicked()` (`[[unlikely]]`). On panic, prints `[CRITICAL] EMERGENCY STOP: SYSTEM PANICKED VIA ARBITER!` to `std::cerr` and exits the monitoring loop.
   - Drains all queued `rte::error_record` entries via `arbiter->try_pop(fault)` and logs `lsn`, `code`, and `severity` to `std::cout`.
2. **Hardware Anomaly Polling (`reticle`):**
   - If `reticle != nullptr`, calls `reticle->harvest_anomaly(error_code, lsn)`.
   - Deduplicates alerts by comparing `lsn != last_kinetic_lsn` (because MSRs do not clear on read).
   - Logs `[KINETIC ANOMALY]` with `lsn` and hex `error_code` to `std::cerr`.
   - If `error_code == 0xDE || error_code == 0x0D` (`[[unlikely]]`), prints `[CRITICAL] EMERGENCY STOP: SILICON DIVERGENCE DETECTED!` and exits the monitoring loop.
3. **TSC-Bounded Yield:**
   - Spins with `_mm_pause()` until `__rdtsc() >= target_tsc` where `target_tsc = __rdtsc() + 30'000'000ULL` (~10 ms at 3 GHz), avoiding OS sleep calls so the Linux CFS scheduler does not penalize thread priority.

## 4. Public API & Signatures
- `template <size_t ArbiterCapacity = 1024> SLAB_COLD void monitor_health(rte::error_arbiter<ArbiterCapacity>* arbiter = nullptr, const security::panoptic_reticle* reticle = nullptr) noexcept`

## 5. Internal Dependencies
- [`slabflux/rte/error_arbiter.hpp`](../../../include/slabflux/rte/error_arbiter.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
