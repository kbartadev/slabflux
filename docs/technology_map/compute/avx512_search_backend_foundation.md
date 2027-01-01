# Foundation: AVX-512 Search Backend (`slabflux/compute/avx512_search_backend.hpp`)

> **Header status:** No `slabflux/compute/avx512_search_backend.hpp` header is currently present in `include/`. `avx512_search_backend` is forward-declared as `template<typename T, size_t Capacity> struct alignas(4096) avx512_search_backend;` in `include/slabflux/compute/divergence_analyzer.hpp`. This document grounds the AVX-512 compute and vectorization mechanisms in the existing `include/slabflux/compute/` headers.

## 1. Theoretical & Hardware Foundation
The `compute` subsystem replaces scalar iteration and runtime branching with width-matched SIMD lanes (`__m512` / `__m256`), masked arithmetic, superscalar instruction-level parallelism (ILP), and compile-time invariant proofs:
- **Masked Anomaly Detection & Reduction (`divergence_analyzer.hpp`)**: Under `__AVX512F__`, 16-lane `float` vectors are classified via `_mm512_fpclass_ps_mask(v, 0x99)` (detecting QNaN, SNaN, and +/- Infinity) and accumulated only across healthy lanes using `_mm512_mask_fmadd_ps` and `_mm512_reduce_add_ps`, with `__AVX2__` and scalar fallbacks.
- **Superscalar ILP Shadowing (`ilp_shadowed_executor.hpp`)**: Fused Multiply-Add (`_mm512_fmadd_ps`, `_mm512_mul_ps`) and AVX-512 conflict detection (`_mm512_conflict_epi32`) execute concurrently across independent execution ports, followed by branchless lane zeroing via `_mm512_maskz_mov_ps`.
- **Policy-Driven SIMD Dispatch (`engine.hpp`)**: `hardware_vector_traits<8>` (`__m256`) and `hardware_vector_traits<16>` (`__m512`) statically bind vector loads/stores to `matrix<float, Extent>` with `static_assert(Extent % StepSize == 0)`.
- **Axiomatic Compile-Time Verification (`axiomatic_vector.hpp`)**: `ErrorLattice` encodes structural and algebraic faults as prime-factorized `uint64_t` nodes (`Join` = LCM, `Meet` = GCD) and verifies invariants at compile time via `static_assert` in `tdd_proofs`.

## 2. Grounding in Codebase
- [`include/slabflux/compute/divergence_analyzer.hpp`](../../../include/slabflux/compute/divergence_analyzer.hpp):
  - Forward declaration: `template<typename T, size_t Capacity> struct alignas(4096) avx512_search_backend;`.
  - `drift_policy` (`BIT_IDENTICAL`, `MSE_BASED`, `PSNR_BASED`), `divergence_analyzer<T, Capacity>` (`has_anomalies`, `calculate_mse`, `calculate_psnr`, `is_identical`, `analyze`, `export_csv`).
- [`include/slabflux/compute/engine.hpp`](../../../include/slabflux/compute/engine.hpp):
  - `matrix<T, Extent>` (`alignas(64)`), `hardware_vector_traits<8>`, `hardware_vector_traits<16>`, `engine<MathPolicy, StepSize = 8>::execute_pulse`.
- [`include/slabflux/compute/ilp_shadowed_executor.hpp`](../../../include/slabflux/compute/ilp_shadowed_executor.hpp):
  - `ilp_shadowed_executor` (`alignas(64)`): `execute_shadowed_loop` using `_mm512_fmadd_ps`, `_mm512_mul_ps`, `_mm512_conflict_epi32`, `_mm512_cmpeq_epi32_mask`, `_mm512_cmpneq_epi32_mask`, `_mm512_maskz_mov_ps`.
- [`include/slabflux/compute/axiomatic_vector.hpp`](../../../include/slabflux/compute/axiomatic_vector.hpp):
  - `slabflux::compute::axiomatic`: `ErrorLattice`, `Validated<T>`, `VectorLane<T, N>`, `tdd_proofs`.

## 3. References
1. **Intel Corporation**. *Intel Architecture Instruction Set Extensions Programming Reference*. (AVX-512 mask registers, conflict detection, and floating-point classification instructions).
2. **Fog, Agner**. (2021). *Optimizing subroutines in assembly language*.
