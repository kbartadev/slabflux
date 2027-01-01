# Foundation: Vector Lane Engine ([`slabflux/compute/vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp))

## 1. Theoretical & Hardware Foundation
The vector lane engine maps data-parallel compute graphs directly onto wide SIMD vector registers to maximize Instruction-Level Parallelism (ILP) and L1 cache residency:

- **Cache-Line Tiling & Alignment**: Aligning state, input, and parameter arrays on 64-byte boundaries (`alignas(64)`) and requiring `(sizeof(T) * Capacity) % 64 == 0` ensures that vector loads and stores never straddle cache lines or trigger partial-line splits.
- **Register-Pressure-Aware Adaptive Unrolling (DIW-E)**: Issuing independent vector operations across multiple unrolled lanes (4x or 2x) saturates out-of-order execution ports and hides vector ALU latency without exceeding physical register file capacity (32 ZMM registers for AVX-512, 16 YMM registers for AVX2) and causing register spills to the stack.
- **Compile-Time Kernel Fusion**: Passing a `KernelGraph` type whose `compute<VecType>(m, i, p)` static template method operates directly on `__m512`, `__m256`, or scalar `T` keeps intermediate values in registers across fused operations without intermediate memory round-trips.
- **Optional Post-ALU Numeric Sanitization**: Guarding NaN/Infinity checks behind compile-time macros (`SLAB_SIMD_SANITIZE_FLOATS_512`, `SLAB_SIMD_SANITIZE_FLOATS_256`) keeps the hot path deterministic when sanitization is disabled while catching floating-point anomalies when enabled.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/compute/vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::compute::vector_lane_engine<KernelGraph, T, Capacity, StrictDIWE = true>` (`alignas(64)`):
    - Compile-time constraints: `Capacity > 0`, `SimdCompatibleData<T>`, and `(sizeof(T) * Capacity) % 64 == 0`.
    - Cache-aligned internal arrays (`alignas(64)`): `memory_state_[Capacity]`, `input_stream_[Capacity]`, `parameters_[Capacity]`.
    - Accessors: `state()`, `inputs()`, `parameters()`, and no-op `set_expected_identity(uint32_t)`.
    - `execute()`:
      - Under `__AVX512F__` (when `T` is `float`): uses `DIWEnforceable<Capacity, 16, 4, 32>` (stride 64), `DIWEnforceable<Capacity, 16, 2, 32>` (stride 32), or `DIWEnforceable<Capacity, 16, 1, 32>` (stride 16) when `StrictDIWE` is true, calling `_mm512_load_ps`, `KernelGraph::template compute<__m512>`, `SLAB_SIMD_SANITIZE_FLOATS_512`, and `_mm512_store_ps`.
      - Under `__AVX2__` (when `T` is `float`): uses `DIWEnforceable<Capacity, 8, 4, 16>` (stride 32), `DIWEnforceable<Capacity, 8, 2, 16>` (stride 16), or `DIWEnforceable<Capacity, 8, 1, 16>` (stride 8) when `StrictDIWE` is true, calling `_mm256_load_ps`, `KernelGraph::template compute<__m256>`, `SLAB_SIMD_SANITIZE_FLOATS_256`, and `_mm256_store_ps`.
      - Scalar fallback: `#pragma GCC unroll 4` loop invoking `KernelGraph::template compute<T>`.
    - `reset_state()`: deterministically zeros `memory_state_` using `_mm512_setzero_si512` / `_mm512_store_ps` (AVX-512), `_mm256_setzero_si256` / `_mm256_store_ps` (AVX2), or a scalar loop.

## 3. References
1. **Intel Corporation**. (2022). *Intel Architecture Instruction Set Extensions Programming Reference*.
2. **Fog, Agner**. (2021). *Optimizing subroutines in assembly language: An optimization guide for x86 platforms*.
3. **Flynn, M. J.** (1972). *Some Computer Organizations and Their Effectiveness*. IEEE Transactions on Computers, C-21(9), 948-960.
