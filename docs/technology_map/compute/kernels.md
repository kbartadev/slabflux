# SlabFlux Compute: Execution Kernels ([`kernels.hpp`](../../../include/slabflux/compute/kernels.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Chaining separate compute functions or virtual operators forces intermediate vector results to spill to L1/stack memory between stages and prevents the compiler from flattening multi-step math into a single register-resident instruction stream.
- **What It Is For & Where It Fits:** `slabflux::compute::kernels` defines `SLAB_FORCE_INLINE` compute functors (`fused_exponential_decay`, `rectified_linear_unit`) and the compile-time `execution_graph<Ops...>` fold composer, dispatching across AVX-512 (`sizeof(VecT) == 64`), AVX2 (`sizeof(VecT) == 32`), and scalar `float`. It is consumed by `vector_lane_engine` (`vector_lane_engine.hpp`) to fuse multi-stage math pipelines in registers.

## 1. Architectural Overview
`slabflux::compute::kernels` houses metaprogrammed mathematical primitives and compile-time graph composition for the `vector_lane_engine`. It enables the C++ compiler to fuse multi-step calculations (such as ReLU and exponential decay) into a singular, flattened CPU instruction stream without intermediate memory stores.

- **Namespace**: `slabflux::compute::kernels`
- **Execution & Memory Model**: Pure register-resident arithmetic (`SLAB_FORCE_INLINE`). Operations are parameterized by vector width `VecT` (`sizeof(VecT) == 64` for AVX-512 `__m512`, `sizeof(VecT) == 32` for AVX2 `__m256`, or scalar `float` fallback), keeping intermediate results in vector/GPR registers across composed graph nodes.

## 2. Data Structures, Memory Layout & Alignment
- `struct fused_exponential_decay` — Stateless kernel functor computing exponential decay via hardware FMA.
- `struct rectified_linear_unit` — Stateless kernel functor computing branchless ReLU (`max(0, m_tau + v_input)`).
- **Graph Logic Identity Tags**:
  - `struct exponential_decay_op {}`
  - `struct relu_op {}`
- `template<typename Op> struct execution_node` — Metaprogrammed execution node dispatching on `std::same_as<Op, ...>` and `sizeof(VecT)`.
- `template<typename... Ops> struct execution_graph` — Variadic typelist composer that sequentially folds `execution_node<Ops>::process(res, i, p)` over `Ops...`.

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time Graph Fusion (`execution_graph<Ops...>`)**:
  - Initializes `VecT res = m` and uses a C++17 fold expression `((res = execution_node<Ops>::process(res, i, p)), ...);` so data remains in registers across all stages before returning to the caller.
- **Hardware-Width Dispatch (`if constexpr (sizeof(VecT) == ...)`)**:
  - **Exponential Decay (`fused_exponential_decay` / `exponential_decay_op`)**: Computes `M_new = m_tau * (1.0f - v_param) + (v_input * v_param)`.
    - `sizeof(VecT) == 32` (AVX2): `_mm256_fmadd_ps(m_tau, _mm256_sub_ps(_mm256_set1_ps(1.0f), v_param), _mm256_mul_ps(v_input, v_param))`.
    - `sizeof(VecT) == 64` (AVX-512): `_mm512_fmadd_ps(...)` when `__AVX512F__` is defined; otherwise returns `m_tau` / `state` unchanged.
    - Scalar fallback: `m_tau * (1.0f - v_param) + (v_input * v_param)`.
  - **Zero-Branch ReLU (`rectified_linear_unit` / `relu_op`)**: Computes `max(0, state + input)` without conditional branches.
    - `sizeof(VecT) == 32` (AVX2): `_mm256_max_ps(_mm256_setzero_ps(), _mm256_add_ps(m_tau, v_input))`.
    - `sizeof(VecT) == 64` (AVX-512): `_mm512_max_ps(_mm512_setzero_ps(), _mm512_add_ps(m_tau, v_input))` when `__AVX512F__` is defined; otherwise returns `m_tau` / `state` unchanged.
    - Scalar fallback: `(m_tau + v_input) > 0.0f ? (m_tau + v_input) : 0.0f`.
  - Unknown `Op` types in `execution_node<Op>::process` return `state` unchanged.

## 4. Public API & Signatures
- `struct fused_exponential_decay`
  - `template <typename VecT> static SLAB_FORCE_INLINE VecT compute(VecT m_tau, VecT v_input, VecT v_param) noexcept`
- `struct rectified_linear_unit`
  - `template <typename VecT> static SLAB_FORCE_INLINE VecT compute(VecT m_tau, VecT v_input, VecT) noexcept`
- `struct exponential_decay_op {}`
- `struct relu_op {}`
- `template<typename Op> struct execution_node`
  - `template<typename VecT> static SLAB_FORCE_INLINE VecT process(VecT state, VecT input, VecT param) noexcept`
- `template<typename... Ops> struct execution_graph`
  - `template<typename VecT> static SLAB_FORCE_INLINE VecT compute(VecT m, VecT i, VecT p) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
