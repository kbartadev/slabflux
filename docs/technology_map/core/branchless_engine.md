# SlabFlux Core: Branchless Engine (`slabflux/core/branchless_engine.hpp`)

> **Header status:** No `slabflux/core/branchless_engine.hpp` header is currently present in `include/`; this document covers [`slabflux/compute/engine.hpp`](../../../include/slabflux/compute/engine.hpp) (see also [`slabflux/compute/vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp)).

## 1. Architectural Overview
Standard C++ numerical loops over heap-allocated arrays suffer from allocation jitter, runtime alignment uncertainty, and conditional branches inside the inner loop, which cause branch-misprediction pipeline flushes and prevent predictable SIMD code generation.

`slabflux::compute::engine` (in `slabflux/compute/engine.hpp`) is a stateless, policy-driven, branchless SIMD execution chassis in namespace `slabflux::compute`. It processes statically bounded, 64-byte-aligned `matrix<float, Extent>` blocks using compile-time-deduced vector register traits (`hardware_vector_traits<StepSize>`, supporting 8-wide AVX2 or 16-wide AVX-512), delivering deterministic `O(Extent / StepSize)` loop execution with zero dynamic allocation and zero hidden side effects. Included by `slabflux/core/simd_engine.hpp` and `slabflux/automation/tensor_node.hpp` to execute `MathPolicy::compute` across uniform contexts or aligned input streams, it provides a lightweight alternative for fixed-extent SIMD matrix updates when `vector_lane_engine`'s multi-array DIW-E unrolling and numeric sanitization are not required.

## 2. Data Structures, Memory Layout & Alignment

### `matrix<T, Extent>`
Declared as `template <typename T, size_t Extent> struct alignas(64) matrix`.
- `T storage[Extent]{0};` — Contiguous, zero-initialized, 64-byte-aligned storage array.

### `hardware_vector_traits<StepSize>`
Primary template declared without definition; specialized for two SIMD widths:

| Specialization | `reg_type` | `load(const float*)` | `store(float*, reg_type)` | `set1(float)` |
| :--- | :--- | :--- | :--- | :--- |
| `hardware_vector_traits<8>` | `__m256` | `_mm256_load_ps` | `_mm256_store_ps` | `_mm256_set1_ps` |
| `hardware_vector_traits<16>` | `__m512` | `_mm512_load_ps` | `_mm512_store_ps` | `_mm512_set1_ps` |

All trait methods are `static SLAB_FORCE_INLINE` and `noexcept`.

### `engine<MathPolicy, StepSize = 8>`
- Type aliases: `traits = hardware_vector_traits<StepSize>`, `vec_t = typename traits::reg_type`.
- Stateless class template; all compute behavior is statically dispatched via `MathPolicy::compute(m_old, v_in, v_par)`.

### Compile-Time Constraints (`static_assert`)
- Both `execute_pulse` overloads enforce:
  `static_assert(Extent % StepSize == 0, "Matrix Extent must be a direct multiple of the SIMD StepSize.");`

## 3. Algorithms, Concurrency & Invariants

### Context-Based `execute_pulse(matrix<float, Extent>&, const InputContext&)`
- Broadcasts `ctx.signal_value` into `v_in` and `ctx.modifier_weight` into `v_par` via `traits::set1`.
- Iterates `i = 0 .. Extent - 1` in increments of `StepSize` with `#pragma GCC unroll 8`.
- Loads `m_old = traits::load(&matrix.storage[i])`, computes `m_new = MathPolicy::compute(m_old, v_in, v_par)`, and stores `traits::store(&matrix.storage[i], m_new)`.

### Stream-Based `execute_pulse(matrix<float, Extent>&, const float* __restrict__ input, size_t count)`
- Precomputes scalar fallback vectors before the loop:
  - `v_in_scalar = (count > 0) ? traits::set1(input[0]) : traits::set1(0.0f)`
  - `v_par = (count > 1) ? traits::set1(input[1]) : traits::set1(0.5f)`
- For each step `i` (`i += StepSize`):
  - Loads `m_old = traits::load(&matrix.storage[i])`.
  - Selects `v_in = (count >= Extent) ? traits::load(&input[i]) : v_in_scalar` (loop-invariant condition).
  - Computes `m_new = MathPolicy::compute(m_old, v_in, v_par)` and stores it back to `matrix.storage[i]`.

### Invariants & Concurrency
- `matrix.storage` and `input` (when `count >= Extent`) must satisfy the alignment requirements of `_mm256_load_ps` (32-byte) or `_mm512_load_ps` (64-byte).
- `engine` holds no mutable state; concurrent calls are safe only when operating on disjoint `matrix` instances.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {
    template <typename T, size_t Extent>
    struct alignas(64) matrix {
        T storage[Extent]{0};
    };

    template <size_t StepSize>
    struct hardware_vector_traits;

    template <typename MathPolicy, size_t StepSize = 8>
    class engine {
    public:
        template <size_t Extent, typename InputContext>
        SLAB_FORCE_INLINE void execute_pulse(matrix<float, Extent>& matrix, const InputContext& ctx) noexcept;

        template <size_t Extent>
        SLAB_HOT void execute_pulse(matrix<float, Extent>& matrix, const float* __restrict__ input, size_t count) noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
