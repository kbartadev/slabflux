# Foundation: Deterministic AI Core ([`slabflux/ai/deterministic_ai_core.hpp`](../../../include/slabflux/ai/deterministic_ai_core.hpp))

## 1. Theoretical & Hardware Foundation
Standard machine learning runtimes introduce latency jitter through dynamic memory allocation, OS thread scheduling, and non-deterministic `libm` transcendental calls. `deterministic_ai_core` enforces bounded, allocation-free execution by combining compile-time tensor geometry, SIMD vectorization, and branchless numerical guards:

- **Compile-Time Tensor Geometry & Alignment**: State and weight buffers (`memory_state`, `weight_matrix`) are statically sized via `tensor_shape<Rows, Cols>` and aligned to 64-byte boundaries (`alignas(64)`), with `__builtin_assume_aligned(..., 64)` enabling aligned 512-bit (`_mm512_load_ps` / `_mm512_store_ps`) and 256-bit (`_mm256_load_ps` / `_mm256_store_ps`) vector loads/stores.
- **SIMD Fused Multiply-Add (FMA) & Runtime ISA Dispatch**: On `cognitive_stimulus` ingestion, the core computes `M_new = (M_old * (1 - eta)) + (confidence * W_old)`. At runtime it dispatches to AVX-512F (`__builtin_cpu_supports("avx512f")`), AVX2 (`__builtin_cpu_supports("avx2")`), or a scalar fallback.
- **Optional Heterogeneous Offload**: When compiled with `__CUDACC__` or `SLABFLUX_ENABLE_CUDA` and `CAPACITY > 1024 * 1024`, `on(const cognitive_stimulus&)` delegates to `slabflux::sys::gpu_accelerator::dispatch_pointwise_update(...)`.
- **Branchless Numerical Poison Scrubbing**: Non-finite values (NaN/Inf) are detected vector-wide via `_mm512_fpclass_ps_mask(raw_out, 0x99)` (AVX-512F), `_mm256_cmp_ps(..., _CMP_UNORD_Q)` (AVX2), or `std::isfinite` (scalar), zeroed/masked, and clamped to `[1e-5f, 1e6f]`. Any poison event triggers anomaly engraving through a 256-entry function-pointer dispatch table (`aphasic_horizon_`).
- **Non-Temporal Cache-Bypassing Reset**: `on(const mesh::origin_reset_event&)` zeroes `memory_state` using `_mm512_stream_ps` followed by `_mm_sfence()`, avoiding L1/L2/L3 cache pollution.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/ai/deterministic_ai_core.hpp`](../../../include/slabflux/ai/deterministic_ai_core.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::ai::tensor_shape<Rows, Cols>` (`ROWS`, `COLS`, `total_elements`).
  - `slabflux::ai::fast_inference_policy` — `activate(float)` (ReLU) and `constexpr` 3rd-order minimax `sigmoid(float)` over `[-5, 5]`.
  - `slabflux::ai::fixed_point_policy<FractionalBits = 8>` — `int32_t` fixed-point `activate` and `mul`.
  - `slabflux::ai::deterministic_ai_core<Shape = tensor_shape<32, 8>>`:
    - `static_assert(Shape::total_elements % 16 == 0)` for ZMM register alignment.
    - `alignas(64) float memory_state[CAPACITY]` and `alignas(64) float weight_matrix[CAPACITY]`.
    - `aphasic_horizon_[256]` (`agnosia_sink_t`): index `0` calls `execute_valid_inference`, indices `1..255` call `execute_void_inference` which invokes `core->tapestry_->engrave_anomaly(fray, lsn)` when `tapestry_` (`const security::semiotic_tapestry*`) is bound via `bind_tapestry`.
    - `compute_stream_internal<VecT, FormulaTransform>` and `compute_stream` (`__AVX512F__` / `__AVX2__`).
    - `on(const cognitive_stimulus& ev)` and `on(const mesh::origin_reset_event& ev)`.
    - `view_state()` returning `std::span<const float, CAPACITY>` and `load_weights(...)`.

## 3. References
1. **IEEE Computer Society**. (2019). *IEEE Standard for Floating-Point Arithmetic* (IEEE 754-2019). (NaN, Inf, and floating-point classification semantics).
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Software Developer's Manual / AVX-512 Intrinsics Reference*. (`_mm512_fmadd_ps`, `_mm512_fpclass_ps_mask`, `_mm512_stream_ps`, `_mm_sfence`).
