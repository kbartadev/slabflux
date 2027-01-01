# SlabFlux Compute: Vector Lane Engine ([`vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp))

## 1. Architectural Overview
Standard C++ loops over dynamically allocated containers (`std::vector`) introduce heap allocation jitter, unpredictable auto-vectorization, pointer-chasing stalls, and runtime remainder-loop branches. When scalar or unaligned loops touch adjacent cache lines across cores or spill vector registers under register pressure, compute latency becomes non-deterministic.

`slabflux::compute::vector_lane_engine` addresses this as SlabFlux's primary compile-time-parameterized, data-parallel SIMD execution engine in namespace `slabflux::compute`. It maps sequential mathematical `KernelGraph` computations (`kernels.hpp`) onto hardware vector lanes (AVX-512, AVX2, or scalar fallback) over fixed-capacity, 64-byte-aligned state, input, and parameter arrays with zero runtime branching in the hot loop. It is used by `nexus_connector.hpp`, `snapshot_manager.hpp`, and `chip_genesis.hpp` for deterministic, single-writer, data-parallel state updates, and delegates cold-path numeric checks to `simd_invariant_guard.hpp`.

Key architectural properties:
- **Zero-allocation, cache-line-tiled storage**: All state, input, and parameter arrays are statically sized (`Capacity`) and aligned to 64-byte cache-line boundaries.
- **Compile-time DIW-E unrolling**: When `StrictDIWE` is enabled, the engine selects an unroll factor (4x, 2x, or 1x vector width) at compile time using `DIWEnforceable` to interleave independent load/compute/store chains without spilling physical vector registers.
- **Cold-path numeric sanitization**: Post-ALU results are checked via `SLAB_SIMD_SANITIZE_FLOATS_512` / `SLAB_SIMD_SANITIZE_FLOATS_256` (active when `SLABFLUX_SIMD_SANITIZE_NUMERICS` is defined).

## 2. Data Structures, Memory Layout & Alignment

### `vector_lane_engine<KernelGraph, T, Capacity, StrictDIWE = true>`
Declared as `class alignas(64) vector_lane_engine`.

| Member | Type | Alignment | Description |
| :--- | :--- | :--- | :--- |
| `memory_state_` | `T[Capacity]` | `alignas(64)` | Zero-initialized persistent state matrix updated in-place by `execute()`. |
| `input_stream_` | `T[Capacity]` | `alignas(64)` | Zero-initialized input lane buffer. |
| `parameters_` | `T[Capacity]` | `alignas(64)` | Zero-initialized parameter/modifier lane buffer. |

### Compile-Time Constraints (`static_assert`)
1. `Capacity > 0` — Capacity must be non-zero.
2. `SimdCompatibleData<T>` — `T` must be a primitive arithmetic type eligible for SIMD vectorization.
3. `(sizeof(T) * Capacity) % 64 == 0` — Total array byte size must be an exact multiple of 64 bytes to tile cleanly across cache lines and prevent false sharing or vector spillage.
4. When `StrictDIWE` is `true` and neither 4x nor 2x unrolling applies, `static_assert(DIWEnforceable<Capacity, 16, 1, 32>)` (AVX-512) or `static_assert(DIWEnforceable<Capacity, 8, 1, 16>)` (AVX2) enforces minimum 16-lane or 8-lane alignment.

## 3. Algorithms, Concurrency & Invariants

### `execute()` Dispatch Hierarchy
`execute()` is marked `SLAB_HOT` and `noexcept`, dispatching at compile time based on ISA macros and `std::is_same_v<T, float>`:
1. **AVX-512 Path (`__AVX512F__` and `T == float`)**:
   - Processes 16 `float` lanes per `__m512` register (`_mm512_load_ps` / `_mm512_store_ps`).
   - If `StrictDIWE == true`:
     - `DIWEnforceable<Capacity, 16, 4, 32>`: 4x unrolled loop (`i += 64`), issuing 4 independent load groups (`v_m0..3`, `v_i0..3`, `v_p0..3`), 4 independent `KernelGraph::template compute<__m512>(...)` calls, 4 `SLAB_SIMD_SANITIZE_FLOATS_512` checks, and 4 `_mm512_store_ps` flushes.
     - `DIWEnforceable<Capacity, 16, 2, 32>`: 2x unrolled loop (`i += 32`).
     - Fallback `DIWEnforceable<Capacity, 16, 1, 32>`: 1x loop (`i += 16`).
   - If `StrictDIWE == false`: 1x loop (`i += 16`).
2. **AVX2 Path (`__AVX2__` and `T == float`)**:
   - Processes 8 `float` lanes per `__m256` register (`_mm256_load_ps` / `_mm256_store_ps`).
   - If `StrictDIWE == true`: selects `DIWEnforceable<Capacity, 8, 4, 16>` (`i += 32`), `DIWEnforceable<Capacity, 8, 2, 16>` (`i += 16`), or `DIWEnforceable<Capacity, 8, 1, 16>` (`i += 8`).
   - If `StrictDIWE == false`: 1x loop (`i += 8`).
3. **Scalar Fallback**:
   - Used when neither AVX-512 nor AVX2 applies, or when `T` is not `float`.
   - Iterates `i = 0 .. Capacity - 1` with `#pragma GCC unroll 4`, invoking `KernelGraph::template compute<T>(memory_state_[i], input_stream_[i], parameters_[i])`.

### `reset_state()` Deterministic Zeroing
`reset_state()` (`SLAB_HOT`, `noexcept`) avoids `std::memset` branching by writing zeros directly across `memory_state_`:
- `__AVX512F__`: `_mm512_store_ps` with `_mm512_castsi512_ps(_mm512_setzero_si512())` in steps of 16.
- `__AVX2__`: `_mm256_store_ps` with `_mm256_castsi256_ps(_mm256_setzero_si256())` in steps of 8.
- Scalar: loop setting `memory_state_[i] = 0`.

### Concurrency Model
`vector_lane_engine` contains no internal synchronization primitives; it is designed for single-writer ownership per thread/core on isolated 64-byte-aligned memory.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {
    template <typename KernelGraph, typename T, size_t Capacity, bool StrictDIWE = true>
    class alignas(64) vector_lane_engine {
    public:
        constexpr vector_lane_engine() noexcept = default;

        [[nodiscard]] SLAB_FORCE_INLINE T* state() noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE const T* state() const noexcept;

        [[nodiscard]] SLAB_FORCE_INLINE T* inputs() noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE T* parameters() noexcept;

        SLAB_FORCE_INLINE void set_expected_identity(uint32_t) noexcept;

        SLAB_HOT void execute() noexcept;
        SLAB_HOT void reset_state() noexcept;
    };
}
```

- `state()`: Returns a mutable or `const` pointer to `memory_state_`.
- `inputs()`: Returns a mutable pointer to `input_stream_`.
- `parameters()`: Returns a mutable pointer to `parameters_`.
- `set_expected_identity(uint32_t)`: No-op preserved for API parity.
- `execute()`: Runs `KernelGraph::compute` across all `Capacity` lanes, updating `memory_state_` in place.
- `reset_state()`: Zeros `memory_state_` deterministically.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/compute/kernels.hpp`](../../../include/slabflux/compute/kernels.hpp)
- [`slabflux/compute/simd_invariant_guard.hpp`](../../../include/slabflux/compute/simd_invariant_guard.hpp)
