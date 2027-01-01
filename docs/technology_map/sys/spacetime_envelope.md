# SlabFlux Sys: Minkowski Data Lattice ([`spacetime_envelope.hpp`](../../../include/slabflux/sys/spacetime_envelope.hpp))

## 1. Architectural Overview
Namespace: `slabflux::sys`

Traditional software integrity checks, such as byte-wise CRC loops, require sequential passes and conditional branches to handle corrupted payloads, introducing branch misprediction penalties and latency jitter on SIMD-heavy paths.

`spacetime_envelope<T>` implements the Minkowski Data Lattice (MDL), a 64-byte cache-line-aligned, zero-copy, branchless integrity wrapper for trivially copyable payloads up to 32 bytes. Replacing traditional CRCs and parity bits with a SIMD-computed spacetime manifold, it binds the payload to a 64-bit temporal sequence (`chronos`) using AVX2 arithmetic (`anchor_to_lightcone()`). On extraction (`extract_via_subsumption()`), the envelope recomputes the expected temporal signature and evaluates equality across all 32-bit AVX2 lanes via an AVX-512VL masked move (`_mm256_maskz_mov_epi32`). Corrupted lanes are not branched on or quarantined; instead, they undergo **Lorentz Subsumption**, collapsing to mathematical zeroes inside CPU registers before being copied to the output value. Downstream containers such as `slabflux::compute::mdl_state_array` store elements as `spacetime_envelope<T>` arrays, and the wrapper is used whenever fixed-size POD state requires branchless temporal integrity verification on AVX2/AVX-512VL hardware.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename T> class alignas(64) spacetime_envelope`
Aligned to a 64-byte cache line (`alignas(64)`), forming a 64-byte Minkowski Spacetime Manifold:

| Field | Type | Size | Description |
| :--- | :--- | :--- | :--- |
| Anonymous `union` | `struct { __m128i space_lower_; __m128i space_upper_; }` / `T space_payload_` / `__m256i raw_space_` | 32 bytes | Spatial payload storage, accessible as two 128-bit lanes, typed `T`, or a 256-bit AVX2 vector. |
| `time_horizon_` | `__m256i` | 32 bytes | Temporal geometry tag computed by `anchor_to_lightcone()`. |

**Compile-Time Constraints (`static_assert`)**:
- `sizeof(T) <= 32` — `"Space coordinates bounded to 32-byte physical payloads"`
- `std::is_trivially_copyable_v<T>` — `"Lattice elements must be strict POD geometry"`

## 3. Algorithms, Concurrency & Invariants
- **Light-Cone Entanglement (`anchor_to_lightcone(uint64_t chronos)`)**:
  1. Broadcasts `chronos` across a 256-bit vector via `_mm256_set1_epi64x`.
  2. Loads `raw_space_` via `_mm256_load_si256` (safe because `spacetime_envelope` is `alignas(64)` and the union is at offset 0).
  3. Computes `geo_add = _mm256_add_epi32(space, t_vec)` and `geo_xor = _mm256_xor_si256(space, t_vec)`.
  4. Projects them into `time_horizon_` using `_mm256_madd_epi16(geo_add, geo_xor)` (adjacent 16-bit signed multiplies summed into 32-bit lanes).
- **Lorentz Subsumption (`extract_via_subsumption(uint64_t chronos)`)**:
  1. Recomputes `expected_horizon` from `raw_space_` and `chronos` using the exact same `_mm256_add_epi32`, `_mm256_xor_si256`, and `_mm256_madd_epi16` sequence.
  2. Evaluates lane-wise 32-bit equality via AVX-512VL/BW `_mm256_cmpeq_epi32_mask(expected_horizon, time_horizon_)`, producing an 8-bit `__mmask8` (`lightcone_mask`).
  3. Executes branchless masked zeroing via `_mm256_maskz_mov_epi32(lightcone_mask, space)`. Any 32-bit lane whose horizon mismatches is zeroed in hardware.
  4. Stores the 32-byte result into an `alignas(32) uint8_t safe_buffer[32]` and copies `sizeof(T)` bytes into `T output` via `__builtin_memcpy` to prevent stack buffer overflow when `sizeof(T) < 32`.
- **ISA & Edge-Case Invariants**:
  - Requires AVX2 (`_mm256_load_si256`, `_mm256_madd_epi16`, `_mm256_store_si256`) and AVX-512VL (`_mm256_cmpeq_epi32_mask`, `_mm256_maskz_mov_epi32`).
  - Both `anchor_to_lightcone` and `extract_via_subsumption` are `noexcept` and branchless.
  - Because `spacetime_envelope` contains no internal atomics or locks, concurrent read/write synchronization between producer and consumer must be managed externally.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

template <typename T>
class alignas(64) spacetime_envelope {
public:
    constexpr spacetime_envelope() noexcept;
    explicit spacetime_envelope(const T& payload) noexcept;

    SLAB_FORCE_INLINE void anchor_to_lightcone(uint64_t chronos) noexcept;
    SLAB_FORCE_INLINE T extract_via_subsumption(uint64_t chronos) const noexcept;
};

} // namespace slabflux::sys
```
- **`constexpr spacetime_envelope() noexcept`**: Zero-initializes `space_lower_`, `space_upper_`, and `time_horizon_`.
- **`explicit spacetime_envelope(const T& payload) noexcept`**: Zero-initializes the manifold and assigns `space_payload_ = payload`.
- **`anchor_to_lightcone(uint64_t chronos) noexcept`**: Marked `SLAB_FORCE_INLINE`. Binds `raw_space_` to `chronos` and stores the resulting manifold in `time_horizon_`.
- **`extract_via_subsumption(uint64_t chronos) const noexcept`**: Marked `SLAB_FORCE_INLINE`. Verifies `time_horizon_` against `chronos`; returns `T` with any mismatched 32-bit lanes zeroed.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — provides `SLAB_FORCE_INLINE`.
