# SlabFlux SECURITY: Minkowski State Matrix ([`slabflux/security/mdl_state_array.hpp`](../../../include/slabflux/security/mdl_state_array.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Software ECC, periodic checksums, or scalar parity checks on in-memory state arrays introduce conditional branches, extra memory-traffic stalls, and unpredictable latency spikes when guarding data at rest against Rowhammer or cosmic-ray bit-flips.
- **What It Is For & Where It Fits:** Implements `minkowski_state_matrix<float, Capacity>`, a 64-byte-aligned AVX2/FMA container that pairs every 8-float payload vector in `data_matrix_` with a negated-product parity vector in `parity_matrix_` anchored to `spatial_tensor_`. On `read_vector`, it evaluates the parity invariant via `_mm256_fmadd_ps` and zero-masks any corrupted lane branchlessly via `_mm256_maskz_mov_epi32`, serving as the `float` matrix implementation for Pillar III (Minkowski Data Lattice) in the Quintipartite Memory Defense.

## 1. Architectural Overview
Namespace: `slabflux::security`

`mdl_state_array.hpp` defines `minkowski_state_matrix<T, Capacity>` and its AVX2/FMA `float` specialization. It pairs every 256-bit vector of stored `float` state with a negated-product parity vector derived from a temporal `spatial_tensor_`, enabling branchless at-rest bit-flip detection and zero-masking on read.

## 2. Data Structures & Memory Layout

### Primary Template
`template <typename T, std::size_t Capacity> class alignas(64) minkowski_state_matrix;` (forward-declared only).

### `float` Specialization (`minkowski_state_matrix<float, Capacity>`)
Enforces `static_assert((Capacity % 8) == 0, "Matrix capacity must be a multiple of 8 floats")`.

| Member | Visibility | Type | Alignment | Purpose |
| :--- | :--- | :--- | :--- | :--- |
| `lattice_capacity` | `public` | `static constexpr std::size_t` | — | Exported capacity constant (`Capacity`) for the parity verifier |
| `data_matrix_` | `private` | `float[Capacity]` | `alignas(64)` | Primary payload storage |
| `parity_matrix_` | `private` | `float[Capacity]` | `alignas(64)` | Companion Minkowski parity storage |
| `spatial_tensor_` | `private` | `__m256` | Natural (32-byte) | Broadcast constant `baseline_clock * 3.14159f` across 8 lanes |

- Both the class and its two matrix arrays are 64-byte aligned (`alignas(64)`), satisfying 32-byte `_mm256_load_ps` / `_mm256_store_ps` alignment requirements and isolating cache lines.

## 3. Algorithms & Invariants
- **Initialization (`minkowski_state_matrix(float baseline_clock)`)**:
  - Sets `spatial_tensor_ = _mm256_set1_ps(baseline_clock * 3.14159f)`.
  - Zero-initializes `data_matrix_` and `parity_matrix_` in 8-float (`__m256`) chunks via `_mm256_store_ps`.
- **Parity Write (`write_vector`)**:
  - Computes `v_kinetic = _mm256_mul_ps(v_data, spatial_tensor_)` and `v_parity = _mm256_sub_ps(_mm256_setzero_ps(), v_kinetic)`.
  - Stores `v_data` to `&data_matrix_[index]` and `v_parity` to `&parity_matrix_[index]`. (`index` must be 8-float aligned and `< Capacity`.)
- **Branchless Verification Read (`read_vector`)**:
  1. Loads `v_data` and `v_parity` from `index` via `_mm256_load_ps`.
  2. Evaluates `v_s2 = _mm256_fmadd_ps(v_data, spatial_tensor_, v_parity)`.
  3. Compares `v_s2` against `0.0f` via `_mm256_cmp_ps_mask(v_s2, _mm256_setzero_ps(), _CMP_EQ_OQ)` to produce `__mmask8 valid_mask`.
  4. Applies `_mm256_maskz_mov_epi32(valid_mask, _mm256_castps_si256(v_data))`, returning valid lanes unchanged and zeroing any lane whose invariant failed.

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

template <typename T, std::size_t Capacity>
class alignas(64) minkowski_state_matrix;

template <std::size_t Capacity>
class alignas(64) minkowski_state_matrix<float, Capacity> {
public:
    static constexpr std::size_t lattice_capacity = Capacity;

    explicit minkowski_state_matrix(float baseline_clock) noexcept;
    SLAB_FORCE_INLINE void write_vector(std::size_t index, __m256 v_data) noexcept;
    SLAB_FORCE_INLINE __m256 read_vector(std::size_t index) const noexcept;
};

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — Provides `SLAB_FORCE_INLINE`.
