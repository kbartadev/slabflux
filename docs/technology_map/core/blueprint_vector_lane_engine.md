# Blueprint: vector_lane_engine.hpp

**Header:** [`include/slabflux/compute/vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp)

## 1. Architectural Role
Data-parallel SIMD execution container in `slabflux::compute` that drives a compile-time `KernelGraph` across contiguous, cache-line-aligned state, input, and parameter arrays without runtime branching.

## 2. Core Components & API Quick-Reference
- `template <typename KernelGraph, typename T, size_t Capacity, bool StrictDIWE = true> class alignas(64) vector_lane_engine`:
  - Compile-time constraints: `Capacity > 0`, `SimdCompatibleData<T>`, and `(sizeof(T) * Capacity) % 64 == 0`.
  - Internal buffers (each `alignas(64)`): `memory_state_[Capacity]`, `input_stream_[Capacity]`, `parameters_[Capacity]`.
  - `constexpr vector_lane_engine() noexcept = default`
  - Accessors: `T* state() noexcept`, `const T* state() const noexcept`, `T* inputs() noexcept`, `T* parameters() noexcept`.
  - `void set_expected_identity(uint32_t) noexcept` — no-op preserved for API parity.
  - `void execute() noexcept` — evaluates `KernelGraph::template compute<VecOrScalar>(state, input, param)` across all `Capacity` elements:
    - **`__AVX512F__` (`T == float`)**: uses `__m512` (16-wide). With `StrictDIWE == true`, selects 4-way unroll (`DIWEnforceable<Capacity, 16, 4, 32>`, step 64), 2-way (`DIWEnforceable<Capacity, 16, 2, 32>`, step 32), or 1-way (`DIWEnforceable<Capacity, 16, 1, 32>`, step 16); applies `SLAB_SIMD_SANITIZE_FLOATS_512`.
    - **`__AVX2__` (`T == float`)**: uses `__m256` (8-wide). With `StrictDIWE == true`, selects 4-way (`DIWEnforceable<Capacity, 8, 4, 16>`, step 32), 2-way (`DIWEnforceable<Capacity, 8, 2, 16>`, step 16), or 1-way (`DIWEnforceable<Capacity, 8, 1, 16>`, step 8); applies `SLAB_SIMD_SANITIZE_FLOATS_256`.
    - **Fallback (other `T` or non-AVX targets)**: scalar loop with `#pragma GCC unroll 4` calling `KernelGraph::template compute<T>(...)`.
  - `void reset_state() noexcept` — zeros `memory_state_` using `_mm512_store_ps` (AVX-512), `_mm256_store_ps` (AVX2), or scalar loop.

## 3. Integration & Constraints
- **Kernel Contract**: `KernelGraph` must provide `template <typename V> static V compute(V state, V input, V param)` for the active vector type (`__m512`, `__m256`, or `T`).
- **Alignment & Sizing**: Total byte size `sizeof(T) * Capacity` must be a multiple of `64`; when `StrictDIWE` is enabled on AVX-512/AVX2 for `float`, `Capacity` must satisfy `DIWEnforceable` for at least 1-way unrolling (multiple of 16 for AVX-512, 8 for AVX2).
- **Numeric Sanitization**: Post-ALU NaN/Infinity checks (`SLAB_SIMD_SANITIZE_FLOATS_512` / `_256`) are controlled by `simd_invariant_guard.hpp` (`SLABFLUX_SIMD_SANITIZE_NUMERICS`).
- **Headers & Sibling Docs**: [`vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp), [`vector_lane_engine.md`](./vector_lane_engine.md), [`foundation_vector_lane_engine.md`](./foundation_vector_lane_engine.md).
