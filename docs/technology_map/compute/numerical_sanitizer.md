# SlabFlux Compute: Numerical Sanitizer ([`numerical_sanitizer.hpp`](../../../include/slabflux/compute/numerical_sanitizer.hpp))

## 1. Architectural Overview
Floating-point compute pipelines can suffer from silent `NaN` propagation or numerical drift across iterations, corrupting downstream state and breaking deterministic replay, yet checking every element with scalar `std::isnan` and conditional branches causes branch mispredictions and stalls SIMD execution pipelines. `slabflux::compute::numerical_sanitizer` and `stability_guard` intercept and cleanse `NaN` and drift-corrupted floating-point lanes in-place across contiguous 16-float AVX-512 (`__m512`) chunks using zero-branching SIMD intrinsics and template-injected stabilization policies. Used by `simd_engine` and `divergence_analyzer`, they return a 64-bit anomaly mask and replace corrupted lanes using either a constant baseline (`baseline_stabilizer`) or adjacent-lane averaging (`neighbor_weighted_stabilizer`).

- **Namespace**: `slabflux::compute`
- **Execution & Memory Model**: Operates in-place on `T* elements` in 16-lane (`__m512`) strides across `Capacity` elements (`SLAB_HOT`). Assumes `elements` (and `reference`, when non-null) are 64-byte aligned and sized as a multiple of 16 floats.

## 2. Data Structures, Memory Layout & Alignment
- **Policy Tag Structs**:
  - `struct baseline_stabilizer {}` — Replaces invalid lanes with a constant `baseline` vector.
  - `struct neighbor_weighted_stabilizer {}` — Replaces invalid lanes with the average of adjacent lanes in the 16-lane SIMD ring.
- `template<typename Policy> struct stability_guard` — Policy-dispatched AVX-512 lane blender.
- `template<typename T, size_t Capacity> struct numerical_sanitizer` — Bulk array sanitizer.

## 3. Algorithms, Concurrency & Invariants
- **SIMD Anomaly & Drift Detection (`numerical_sanitizer::sanitize`)**:
  - Iterates `i = 0; i < Capacity; i += 16`, loading `__m512 v_data = _mm512_load_ps(&elements[i])`.
  - **NaN Detection**: Computes `invalid_mask = _mm512_cmp_ps_mask(v_data, v_data, _CMP_UNORD_Q)` (16-bit mask of unordered/NaN lanes).
  - **Differential Drift Check**: If `reference != nullptr && critical_drift > 0`, loads `v_ref = _mm512_load_ps(&reference[i])`, computes `|v_data - v_ref|` by masking the sign bit with `0x7FFFFFFF` (`v_abs_mask`), and ORs `_mm512_cmp_ps_mask(v_diff, v_drift, _CMP_GT_OQ)` into `invalid_mask`.
  - **Cold Correction Path (`SL_EXPECT_FALSE(invalid_mask != 0)`)**:
    - Accumulates `cumulative_mask |= (static_cast<uint64_t>(invalid_mask) << (i & 63))`.
    - Computes a local `v_correction` if `weighted` is `true` (via `_mm512_alignr_epi32` shifts by `15` and `1` and multiplying their sum by `0.5f`), though the value written back is produced by `stability_guard<GuardPolicy>::apply(v_data, invalid_mask, v_baseline)` and stored to `&elements[i]`.
  - Returns `cumulative_mask` (`uint64_t`).
- **Policy Blending (`stability_guard<Policy>::apply`)**:
  - `baseline_stabilizer`: `_mm512_mask_blend_ps(mask, data, baseline)`.
  - `neighbor_weighted_stabilizer`: Circularly shifts `data` as 32-bit integers by 15 lanes (`v_prev`) and 1 lane (`v_next`) using `_mm512_alignr_epi32`, computes `0.5f * (v_prev + v_next)`, and blends via `_mm512_mask_blend_ps(mask, data, v_smoothed)`.

## 4. Public API & Signatures
- `struct baseline_stabilizer {}`
- `struct neighbor_weighted_stabilizer {}`
- `template<typename Policy> struct stability_guard`
  - `static SLAB_FORCE_INLINE __m512 apply(__m512 data, __mmask16 mask, __m512 baseline) noexcept`
- `template<typename T, size_t Capacity> struct numerical_sanitizer`
  - `template<typename GuardPolicy = baseline_stabilizer> static SLAB_HOT uint64_t sanitize(T* elements, T baseline, bool weighted = false, const T* reference = nullptr, T critical_drift = 0) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
