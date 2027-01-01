# SlabFlux Compute: Divergence Analyzer ([`divergence_analyzer.hpp`](../../../include/slabflux/compute/divergence_analyzer.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Scalar floating-point comparisons across large state vectors are too slow for hot-path parity checks, unmasked `NaN`/`Inf` lanes poison aggregate error metrics like MSE, and logging mismatches via `std::cerr` or `syslog` introduces syscalls and I/O stalls on the critical path.
- **What It Is For & Where It Fits:** `slabflux::compute::divergence_analyzer` compares live `avx512_search_backend` state blocks against reference snapshots using AVX-512 masked reductions (`calculate_mse`, `calculate_psnr`, `is_identical`, `has_anomalies`) and records anomalies via `blackbox_recorder` and `kinetic_inscription` without syscalls. It is invoked by `branchless_engine` (`simd_engine.hpp`) and `rte::environment` (`environment.hpp`) for deterministic state-drift auditing.

## 1. Architectural Overview
The `divergence_analyzer` guarantees bit-exact execution parity across the distributed mesh. It compares the active engine state against a known-good reference state (or snapshot) to identify specific SIMD lanes that have drifted.

## 2. Drift Policies
The analyzer supports multiple hardware-accelerated comparison policies:
- **BIT_IDENTICAL**: Reports any non-zero difference.
- **MSE_BASED**: Computes Mean Squared Error (MSE) and reports if it exceeds a dynamic threshold.
- **PSNR_BASED**: Computes Peak Signal-to-Noise Ratio (PSNR) to measure structural signal degradation.

## 3. AVX-512 Horizontal Reduction
State comparisons avoid scalar loops. The analyzer uses AVX-512 `_mm512_sub_ps` and `_mm512_mask_fmadd_ps` to compute squared errors across 16 lanes simultaneously, followed by a horizontal reduction (`_mm512_reduce_add_ps`). It masks out NaN/Inf anomalies to prevent poisoned data from skewing the MSE calculation.

## 4. Zero-Syscall Telemetry
If a divergence is detected, the analyzer does not call `std::cerr` or `syslog`. Instead, it uses **Kinetic Inscription** to engrave the anomaly (Error Code `0x0D` and the LSN) directly into the CPU's Last Branch Record (LBR) MSR. This ensures that detecting an error never stalls the critical path.

## API & Symbols Reference
- `struct avx512_search_backend`
- `enum class drift_policy`
- `struct drift_offender`
- `has_anomalies()`
- `constexpr()`
- `calculate_mse()`
- `calculate_psnr()`
- `is_identical()`
- `export_csv()`
- `test()`

## Internal Dependencies
- [`slabflux/sys/blackbox_recorder.hpp`](../../../include/slabflux/sys/blackbox_recorder.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
