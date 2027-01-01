# SlabFlux SECURITY: Minkowski Data Lattice ([`slabflux/security/minkowski_lattice.hpp`](../../../include/slabflux/security/minkowski_lattice.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Data held at rest in RAM (such as state matrices and order books) is exposed to Rowhammer attacks and soft-error bit-flips, while conventional software memory scrubbing or scalar parity checks add branch mispredictions and cache-polluting verification loops to the compute path.
- **What It Is For & Where It Fits:** Implements Pillar III (Minkowski Data Lattice) of the Quintipartite Memory Defense via `mdl_state_array<T, Capacity>` (providing a complete AVX2/FMA `float` specialization and a `uint32_t` skeleton). It binds stored 256-bit vectors to a temporal `spatial_tensor_` epoch anchor on `write_vector` and performs branchless FMA verification and zero-masking ("Lorentz Subsumption") on `read_vector`, allowing downstream compute stages to absorb corrupted lanes algebraically as zero without branching or stalling.

## 1. Architectural Overview
Namespace: `slabflux::security`

`minkowski_lattice.hpp` implements **Pillar III: Minkowski Data Lattice (MDL)**, a zero-branching at-rest memory defense matrix designed to detect cosmic-ray bit-flips and Rowhammer corruption. Each 256-bit data vector is paired with a parity vector satisfying the Light-Cone invariant $s^2 = (\text{Data} \cdot \text{Tensor}) + \text{Parity} = 0$, with corrupted lanes zero-masked in hardware on read ("Lorentz Subsumption").

## 2. Data Structures & Memory Layout

### Primary Template
`template <typename T, std::size_t Capacity> class alignas(64) mdl_state_array;` (forward-declared only).

### `float` Specialization (`mdl_state_array<float, Capacity>`)
Enforces `static_assert((Capacity % 8) == 0, "MDL capacity must be a multiple of the 256-bit vector width (8 floats)")`.

| Member | Visibility | Type | Alignment | Purpose |
| :--- | :--- | :--- | :--- | :--- |
| `data_matrix_` | `private` | `float[Capacity]` | `alignas(64)` | Primary payload array |
| `parity_matrix_` | `private` | `float[Capacity]` | `alignas(64)` | Light-Cone parity array |
| `spatial_tensor_` | `private` | `__m256` | Natural (32-byte) | Broadcast epoch anchor `baseline_clock * 3.14159f` |

### `uint32_t` Specialization (`mdl_state_array<uint32_t, Capacity>`)
Enforces `static_assert((Capacity % 8) == 0, "MDL capacity must be a multiple of the 256-bit vector width (8 dwords)")`. Currently a skeleton declaration containing only the `static_assert` and design notes referencing `_mm256_mullo_epi32`, `_mm256_add_epi32`, and `_mm256_maskz_mov_epi32`.

## 3. Algorithms & Invariants
- **Initialization (`mdl_state_array(float baseline_clock)`)**:
  - Sets `spatial_tensor_ = _mm256_set1_ps(baseline_clock * 3.14159f)`.
  - Zeroes `data_matrix_` and `parity_matrix_` in 8-float strides using `_mm256_store_ps`.
- **Light-Cone Parity Write (`write_vector`)**:
  - Computes `v_kinetic = _mm256_mul_ps(v_data, spatial_tensor_)` and `v_parity = _mm256_sub_ps(_mm256_setzero_ps(), v_kinetic)`.
  - Stores `v_data` and `v_parity` at `index`.
- **Lorentz Subsumption Read (`read_vector`)**:
  1. Loads `v_data` and `v_parity` from `index` via `_mm256_load_ps`.
  2. Recomputes `v_s2 = _mm256_fmadd_ps(v_data, spatial_tensor_, v_parity)`.
  3. Compares `v_s2 == 0.0f` via `_mm256_cmp_ps_mask(v_s2, _mm256_setzero_ps(), _CMP_EQ_OQ)` into `__mmask8 valid_mask`.
  4. Zero-masks any lane where `valid_mask` bit is `0` via `_mm256_maskz_mov_epi32(valid_mask, _mm256_castps_si256(v_data))`.

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

template <typename T, std::size_t Capacity>
class alignas(64) mdl_state_array;

template <std::size_t Capacity>
class alignas(64) mdl_state_array<float, Capacity> {
public:
    explicit mdl_state_array(float baseline_clock) noexcept;
    SLAB_FORCE_INLINE void write_vector(std::size_t index, __m256 v_data) noexcept;
    SLAB_FORCE_INLINE __m256 read_vector(std::size_t index) const noexcept;
};

template <std::size_t Capacity>
class alignas(64) mdl_state_array<uint32_t, Capacity> {
    // Skeleton specialization (static_assert only)
};

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — Provides `SLAB_FORCE_INLINE`.
