# SlabFlux Compute: ILP Shadowed Executor ([`slabflux/compute/ilp_shadowed_executor.hpp`](../../../include/slabflux/compute/ilp_shadowed_executor.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Running identity or integrity validation in a separate pass or behind conditional branches after SIMD arithmetic doubles memory traffic, adds extra cycles, and exposes the pipeline to branch mispredictions and stale or duplicate lane-identity corruption.
- **What It Is For & Where It Fits:** `slabflux::compute::ilp_shadowed_executor` interleaves 512-bit AVX-512 FMA compute with hardware conflict detection (`_mm512_conflict_epi32`) and identity masking inside the same unrolled superscalar instruction window. Use it on 64-byte-aligned `state_matrix`, `weight_matrix`, and `identity_matrix` buffers when vectorized arithmetic must be atomically gated against duplicate or mismatched lane identities in a single pass.

## 1. Architectural Overview
`slabflux::compute::ilp_shadowed_executor` executes 512-bit AVX-512 floating-point business logic (FMA) and hardware conflict-detection integrity validation (`VPCONFLICTD`) concurrently within the same superscalar Instruction-Level Parallelism (ILP) window.

- **Namespace**: `slabflux::compute`
- **Execution & Memory Model**: Stateless `alignas(64)` executor class operating on contiguous 16-float (`512-bit`) vectors via `__restrict__`-qualified pointers (`state_matrix`, `weight_matrix`, `identity_matrix`, `aphasic_horizon`).
- **Hardware Targeting**: Requires AVX-512F and AVX-512CD (`_mm512_conflict_epi32`), dispatching FMA arithmetic to ports 0 & 1 while conflict detection executes in parallel on port 5.

## 2. Data Structures, Memory Layout & Alignment
- `class alignas(64) ilp_shadowed_executor` — Cache-line-aligned stateless executor containing only `static SLAB_HOT void execute_shadowed_loop(...) noexcept`.
- **Buffer Requirements**:
  - `state_matrix`: `float* __restrict__` — 64-byte aligned array of at least `num_vectors * 16` floats (loaded/stored with `_mm512_load_ps` / `_mm512_store_ps`).
  - `weight_matrix`: `const float* __restrict__` — 64-byte aligned array of at least `num_vectors * 16` floats.
  - `identity_matrix`: `const uint32_t* __restrict__` — 64-byte aligned array of at least `num_vectors * 16` 32-bit identity tags (loaded with `_mm512_load_si512`).
  - `aphasic_horizon`: `uint8_t* __restrict__` — parameter accepted by `execute_shadowed_loop` (currently unused in the loop body).

## 3. Algorithms, Concurrency & Invariants
Inside `execute_shadowed_loop`, broadcast constants (`v_decay`, `v_conf`, `v_expected_id`) are hoisted outside a `#pragma GCC unroll 4` loop over `0 .. num_vectors - 1`. Each iteration processes 16 lanes:
1. **Dual Load**: Loads `v_state`, `v_weight`, and `v_identity` for chunk `i * 16`.
2. **Superscalar ILP Execution**:
   - **Business Logic**: `v_state = _mm512_fmadd_ps(v_state, v_decay, _mm512_mul_ps(v_weight, v_conf))`.
   - **Security / Conflict Detection**: Computes intra-vector duplicate conflicts via `v_conflict = _mm512_conflict_epi32(v_identity)`.
3. **Branchless Masking & Lorentz Subsumption**:
   - `valid_mask = _mm512_cmpeq_epi32_mask(v_identity, v_expected_id)`
   - `conflict_mask = _mm512_cmpneq_epi32_mask(v_conflict, _mm512_setzero_si512())`
   - `final_valid_mask = valid_mask & (~conflict_mask)`
   - `v_state = _mm512_maskz_mov_ps(final_valid_mask, v_state)` — zero-masks any lane whose identity does not match `expected_identity` or has an intra-vector conflict.
4. **Store**: Writes `v_state` back to `&state_matrix[i * 16]`.

## 4. Public API & Signatures
- `class alignas(64) ilp_shadowed_executor`
  - `static SLAB_HOT void execute_shadowed_loop(float* __restrict__ state_matrix, const float* __restrict__ weight_matrix, const uint32_t* __restrict__ identity_matrix, size_t num_vectors, float decay_factor, float confidence, uint32_t expected_identity, uint8_t* __restrict__ aphasic_horizon) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
