# SlabFlux Compute: Mathematical Policies ([`slabflux/compute/mathematical_policies.hpp`](../../../include/slabflux/compute/mathematical_policies.hpp))

## 1. Architectural Overview
In tight SIMD compute loops, recomputing loop-invariant scalar expressions (such as `1.0f - K - eta` or `1.0 - Viscosity`), broadcasting scalars into vector registers on every iteration, or dispatching update formulas through virtual functions or function pointers introduces redundant ALU instructions, register pressure, and indirect-branch overhead. `slabflux::compute::policies` eliminates that overhead by providing zero-state, compile-time policy functors (`ai_exponential_decay` for 256-bit AVX2 `__m256` and `physics_viscosity_integration` for 512-bit AVX-512 `__m512`) that inline directly into hot-path SIMD kernels. Callers precompute and broadcast loop-invariant parameters into a context struct `ctx` outside the loop and pass the policy type to execute the state update in 1–2 FMA/multiply instructions.

- **Namespace**: `slabflux::compute::policies`
- **Execution & Memory Model**: Zero-state policy structs with `SLAB_FORCE_INLINE` static `compute()` methods operating directly on SIMD registers (`__m256` / `__m512`) and a generic `const auto& ctx` context object.

## 2. Data Structures, Memory Layout & Alignment
- `struct ai_exponential_decay` — Stateless policy struct for 256-bit AVX2 exponential decay (`__m256`). Expects `ctx` to expose `v_scale` and `v_impulse` (`__m256` members).
- `struct physics_viscosity_integration` — Stateless policy struct for 512-bit AVX-512 physical viscosity integration (`__m512`). Expects `ctx` to expose `v_stim`, `v_conf`, and `v_visc_scale` (`__m512` members).

## 3. Algorithms, Concurrency & Invariants
- **AI Exponential Decay (`ai_exponential_decay::compute`)**:
  - Computes `M_new = m_tau * (1.0f - K - eta) + (K * E)` in a single `_mm256_fmadd_ps(m_tau, ctx.v_scale, ctx.v_impulse)` instruction, relying on the caller to precompute `ctx.v_scale` and `ctx.v_impulse` outside the inner loop.
- **Physics Viscosity Integration (`physics_viscosity_integration::compute`)**:
  - Computes `S_new = (S_old + (I * C)) * (1.0 - Viscosity)` in two instructions:
    1. `v_integrated = _mm512_fmadd_ps(ctx.v_stim, ctx.v_conf, v_state)`
    2. `return _mm512_mul_ps(v_integrated, ctx.v_visc_scale)`

## 4. Public API & Signatures
- `struct ai_exponential_decay`
  - `static SLAB_FORCE_INLINE __m256 compute(__m256 m_tau, const auto& ctx) noexcept`
- `struct physics_viscosity_integration`
  - `static SLAB_FORCE_INLINE __m512 compute(__m512 v_state, const auto& ctx) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
