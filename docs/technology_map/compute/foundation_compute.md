# Foundation: Compute & Vectorization

## 1. Theoretical & Hardware Foundation
The `slabflux::compute` subsystem combines SIMD-vectorized numerical kernels, superscalar instruction-level parallelism (ILP), hardware-accelerated drift diagnostics, and compile-time algebraic verification:
- **Policy-Driven SIMD Dispatch (`engine.hpp`)**: `hardware_vector_traits` abstracts 256-bit (`__m256`, `StepSize = 8`) and 512-bit (`__m512`, `StepSize = 16`) aligned load/store/broadcast primitives over `alignas(64)` `matrix<T, Extent>` blocks, enforcing `Extent % StepSize == 0` at compile time.
- **Superscalar ILP Shadowing (`ilp_shadowed_executor.hpp`)**: Unrolled loops (`#pragma GCC unroll 4`) issue Fused Multiply-Add (`_mm512_fmadd_ps`, `_mm512_mul_ps`) concurrently with AVX-512 conflict detection (`_mm512_conflict_epi32`) and mask evaluation (`_mm512_cmpeq_epi32_mask`, `_mm512_cmpneq_epi32_mask`), using `_mm512_maskz_mov_ps` for branchless zeroing of invalid lanes.
- **IEEE 754 Anomaly & Drift Analysis (`divergence_analyzer.hpp`)**: Classifies NaN/Inf lanes via `_mm512_fpclass_ps_mask(v, 0x99)` (with AVX2 and scalar fallbacks), computes masked MSE (`_mm512_mask_fmadd_ps`, `_mm512_reduce_add_ps`) and PSNR, and evaluates `drift_policy` (`BIT_IDENTICAL`, `MSE_BASED`, `PSNR_BASED`).
- **Gödel-Numbered Error Lattice (`axiomatic_vector.hpp`)**: Encodes lane/topology invariants as prime-factorized `uint64_t` lattice nodes (`Join` = LCM, `Meet` = GCD) and verifies masked vector invariants at compile time via `static_assert`.

## 2. Grounding in Codebase
- [`include/slabflux/compute/engine.hpp`](../../../include/slabflux/compute/engine.hpp):
  - `matrix<T, Extent>` (`alignas(64)`), `hardware_vector_traits<8>`, `hardware_vector_traits<16>`, `engine<MathPolicy, StepSize = 8>::execute_pulse`.
- [`include/slabflux/compute/ilp_shadowed_executor.hpp`](../../../include/slabflux/compute/ilp_shadowed_executor.hpp):
  - `ilp_shadowed_executor` (`alignas(64)`): `execute_shadowed_loop`.
- [`include/slabflux/compute/divergence_analyzer.hpp`](../../../include/slabflux/compute/divergence_analyzer.hpp):
  - Forward-declared `avx512_search_backend`, `drift_policy`, `divergence_analyzer<T, Capacity>` (`has_anomalies`, `calculate_mse`, `calculate_psnr`, `is_identical`, `analyze`, `export_csv`).
- [`include/slabflux/compute/axiomatic_vector.hpp`](../../../include/slabflux/compute/axiomatic_vector.hpp):
  - `slabflux::compute::axiomatic`: `ErrorLattice` (`NoError`, `InvalidState`, `LaneCountMismatch`, `InvalidMask`, `TopologyViolation`, `gcd`, `Join`, `Meet`, `Has`), `Validated<T>`, `VectorLane<T, N>`, `tdd_proofs`.

## 3. References
1. Intel Corporation. *Intel® 64 and IA-32 Architectures Optimization Reference Manual*.
2. Fog, Agner. *Instruction tables: Lists of instruction latencies, throughputs and micro-operation breakdowns for Intel, AMD, and VIA CPUs*, 2024.
3. IEEE Computer Society. *IEEE Standard for Floating-Point Arithmetic (IEEE 754-2019)*.
4. Hennessy, J. L., & Patterson, D. A. *Computer Architecture: A Quantitative Approach*, Morgan Kaufmann.
5. Schneider, Fred B. "Implementing Fault-Tolerant Services Using the State Machine Approach", *ACM Computing Surveys*, 1990.
