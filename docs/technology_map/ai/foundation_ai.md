# Foundation: Deterministic AI & Cognitive Compute

## 1. Theoretical & Hardware Foundation
The `ai` subsystem implements deterministic, allocation-free state updates suitable for latency-sensitive event pipelines:

- **Cache-Line Geometry**: Input stimuli (`cognitive_stimulus`) are 64-byte aligned and padded to 1024 bytes (`16` cache lines), while tensor state and weight arrays (`memory_state`, `weight_matrix`) are 64-byte aligned and constrained to multiples of 16 `float` elements so 512-bit SIMD loads/stores operate without unaligned splits.
- **Branchless Transcendentals & Arithmetic**: `fast_inference_policy` eliminates `libm` (`std::exp`) jitter via a `constexpr` 3rd-order minimax sigmoid approximation on `[-5, 5]` and branchless ReLU; `fixed_point_policy` provides integer `int32_t` arithmetic parameterized by `FractionalBits`.
- **Vectorized FMA & Poison Scrubbing**: `deterministic_ai_core::on(const cognitive_stimulus&)` executes `M_new = (M_old * (1 - eta)) + (confidence * W_old)` across AVX-512F (`_mm512_fmadd_ps`, `_mm512_fpclass_ps_mask`), AVX2 (`_mm256_fmadd_ps`, `_mm256_cmp_ps` with `_CMP_UNORD_Q`), or scalar fallback, clamping outputs to `[1e-5f, 1e6f]` and routing non-finite anomalies through `aphasic_horizon_` to `semiotic_tapestry::engrave_anomaly`.
- **Non-Temporal Reset**: `on(const mesh::origin_reset_event&)` clears `memory_state` via `_mm512_stream_ps` and `_mm_sfence()` to avoid evicting active cache lines.

## 2. Grounding in Codebase
- **Headers**:
  - [`include/slabflux/ai/cognitive_stimulus.hpp`](../../../include/slabflux/ai/cognitive_stimulus.hpp)
  - [`include/slabflux/ai/deterministic_ai_core.hpp`](../../../include/slabflux/ai/deterministic_ai_core.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::ai::cognitive_stimulus` (`alignas(64)`, `sizeof(cognitive_stimulus) % 64 == 0`, `raw_token`, `confidence`, `source_lsn`, `_pad`, `_tensor_pad[1004]`).
  - `slabflux::ai::tensor_shape<Rows, Cols>`, `slabflux::ai::fast_inference_policy`, `slabflux::ai::fixed_point_policy<FractionalBits>`.
  - `slabflux::ai::deterministic_ai_core<Shape>`: `CAPACITY`, `memory_state`, `weight_matrix`, `eta`, `bind_tapestry`, `view_state`, `load_weights`, `compute_stream`, `compute_stream_internal`, `on(const cognitive_stimulus&)`, `on(const mesh::origin_reset_event&)`, `aphasic_horizon_[256]`.

## 3. References
1. **Shazeer, Noam, et al.** (2017). *Outrageously Large Neural Networks: The Sparsely-Gated Mixture-of-Experts Layer*. ICLR.
2. **Intel Corporation**. *Intel® Advanced Vector Extensions 512 (Intel® AVX-512) for AI*, Intel Architecture Reference.
