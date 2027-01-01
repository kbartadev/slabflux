# SlabFlux Compute: Vector Lane 256 ([`vector_lane_256.hpp`](../../../include/slabflux/compute/vector_lane_256.hpp))

## 1. Architectural Overview
Scalar loops over state arrays fail to exploit AVX2 vector parallelism, while naive floating-point or unguarded SIMD loops can suffer from subnormal drift, 32-byte alignment faults, register spilling, and cache pollution during bulk state synchronization.

In `slabflux::compute`, `vector_lane_256<NumLanes, StrictDIWE>` is a fixed-point (Q10) AVX2 stateful reduction engine for deterministic, cache-friendly multi-lane signal filtering on AVX2 hardware. It maintains an array of `int32_t` lane states updated via a 10-bit fixed-point exponential filter during `propagate()` and supports cache-bypassing non-temporal streaming (`_mm256_stream_si256`) during `sync_state()`. Using `simd_invariant_guard.hpp` concepts and runtime alignment checks under single-writer, zero-allocation, `noexcept` execution, `StrictDIWE = true` enables **Deterministic ILP Window Enforcement (DIW-E)** to select a compile-time unroll factor (4-way, 2-way, or 1-way) that fits within the 16 architectural YMM registers without spilling.

## 2. Data Structures, Memory Layout & Alignment

### `template<size_t NumLanes = 64, bool StrictDIWE = true> struct alignas(64) vector_lane_256`
- **Compile-Time Constraints:**
  - `static_assert(PerfectSIMDUnroll<NumLanes, 8>, "NumLanes must be a multiple of 8 for SIMD AVX2 alignment.");`
  - `static_assert(sizeof(int32_t) * NumLanes % 32 == 0, "State matrix breaks 256-bit boundary.");`
- **Fields:**
  - `alignas(64) int32_t states[NumLanes]{0};` — 64-byte aligned fixed-point state lanes, zero-initialized.
  - `int32_t alpha{922};` — 10-bit fixed-point decay weight ($\approx 0.900$ in Q10).
  - `int32_t beta{102};` — 10-bit fixed-point input weight ($\approx 0.100$ in Q10).
  - `uint64_t last_lsn{0};` — Temporal horizon marker recording the latest processed LSN.

## 3. Algorithms, Concurrency & Invariants
- **Fixed-Point AVX2 State Propagation (`propagate(int32_t signal, uint64_t lsn)`):**
  1. Updates `last_lsn = lsn`.
  2. Broadcasts `signal`, `alpha`, `beta`, `v_signal_beta = _mm256_mullo_epi32(v_signal, v_beta)`, and `v_round = 512` (0.5 in Q10 scale).
  3. For each 8-lane `__m256i` vector `v` in `states`:
     $$v_{\text{new}} = (v \cdot \alpha + \text{signal} \cdot \beta + 512) \gg 10$$
     computed using `_mm256_mullo_epi32`, `_mm256_add_epi32`, and `_mm256_srai_epi32(..., 10)`.
  4. **DIW-E Unroll Selection:** When `StrictDIWE == true`:
     - Uses 4-way unrolling (`i += 32`) if `DIWEnforceable<NumLanes, 8, 4, 16>`.
     - Else uses 2-way unrolling (`i += 16`) if `DIWEnforceable<NumLanes, 8, 2, 16>`.
     - Else asserts `DIWEnforceable<NumLanes, 8, 1, 16>` and uses 1-way (`i += 8`).
     When `StrictDIWE == false`, uses the 1-way (`i += 8`) loop directly.
- **Non-Temporal State Sync (`sync_state(const int32_t* __restrict__ sanctified_states_in, uint64_t lsn)`):**
  1. Enforces 32-byte pointer alignment via `SLAB_SIMD_CHECK_ALIGNMENT_32(sanctified_states)` (which traps via `simd_hardware_trap` if misaligned, unless `SLABFLUX_SIMD_NO_CHECKS` is defined).
  2. Updates `last_lsn = lsn`.
  3. Loads 8 lanes at a time with `_mm256_loadu_si256` and writes directly to `states` bypassing the cache via `_mm256_stream_si256`.
  4. Executes `_mm_sfence()` to order the non-temporal streaming stores.
- **Concurrency:** Not internally synchronized; single-writer ownership is assumed.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {

    template<size_t NumLanes = 64, bool StrictDIWE = true>
    struct alignas(64) vector_lane_256 {
        alignas(64) int32_t states[NumLanes]{0};
        int32_t alpha{922};
        int32_t beta{102};
        uint64_t last_lsn{0};

        SLAB_FORCE_INLINE void set_expected_identity(uint32_t) noexcept;
        inline void propagate(int32_t signal, uint64_t lsn) noexcept;
        inline void sync_state(const int32_t* __restrict__ sanctified_states_in, uint64_t lsn) noexcept;
    };

} // namespace slabflux::compute
```

- `set_expected_identity(uint32_t) noexcept`: No-op preserved for API parity.
- `propagate(int32_t signal, uint64_t lsn) noexcept`: Updates `last_lsn` and all `NumLanes` elements in `states`.
- `sync_state(const int32_t* __restrict__ sanctified_states_in, uint64_t lsn) noexcept`: Validates 32-byte alignment of `sanctified_states_in`, streams `NumLanes` `int32_t` values into `states`, and fences with `_mm_sfence()`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/compute/simd_invariant_guard.hpp`](../../../include/slabflux/compute/simd_invariant_guard.hpp)
