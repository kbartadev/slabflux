# SlabFlux Core: Autotelic Chrysalis ([`autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp))

## 1. Architectural Overview
Standard cryptographic MACs, algebraic CRCs, or exception-based validation paths introduce multi-cycle scalar dependencies, lookup-table cache misses, and control-flow branches when verifying small fixed-size network payloads on ultra-low-latency paths.

`slabflux::net::autotelic_chrysalis` is a 512-bit, cache-line-aligned SIMD integrity envelope in namespace `slabflux::net` that binds a trivially copyable payload (`T`, `<= 64` bytes) to a `uint64_t` heartbeat. Rather than cryptographic hashes or algebraic checksums, it validates payloads through **Indexical Exhaustion** using AVX-512 BITALG silicon shearing (`_mm512_bitshuffle_epi64_mask` / `VPSHUFBITQMB`) and returns a branchless 8-bit fray signature. Used by `egress_shield_wiring.hpp` and `rte/environment.hpp` on AVX-512BITALG hosts, it detects payload or heartbeat corruption without branching or raising exceptions, allowing callers to handle corruption via Teleological Agnosia (shifting execution into a terminal no-op path without invoking arbitration).

## 2. Data Structures, Memory Layout & Alignment

### `autotelic_chrysalis<T>`
Declared as `class alignas(64) autotelic_chrysalis`.

| Member | Type | Description |
| :--- | :--- | :--- |
| `somatic_payload_` / `somatic_vector_` | `union { T somatic_payload_; __m512i somatic_vector_; }` | 512-bit Somatic Strand holding the user payload `T` aliased to an AVX-512 integer register. |
| `ecdysian_anchor_` | `__m512i` | 512-bit Ecdysian Anchor storing the neutralized, payload-XORed sequence map. |

### Compile-Time Constraints (`static_assert`)
1. `sizeof(T) <= 64` — Somatic Strand must fit within 512 bits.
2. `std::is_trivially_copyable_v<T>` — Strand must be non-dynamic.

## 3. Algorithms, Concurrency & Invariants

### `fold_fray(__mmask64 mask)`
Folds a 64-bit AVX-512 bitmask into an 8-bit summary byte (`uint8_t`). Each 8-bit lane (`0xFF << (8 * k)` for `k = 0..7`) sets bit `1 << k` in the returned `uint8_t` if any bit in that byte lane is non-zero.

### `weave(uint64_t chronological_heartbeat)`
Constructs `ecdysian_anchor_` for a given `chronological_heartbeat`:
1. Broadcasts `chronological_heartbeat` across all eight 64-bit lanes via `_mm512_set1_epi64`.
2. Loads `somatic_vector_` via `_mm512_load_si512`.
3. Computes a bit-shuffle mask `pf = _mm512_bitshuffle_epi64_mask(ecdysian_anchor_, somatic)` and folds it with `fold_fray(pf)` into `preview_fray`.
4. Blends zero into any 64-bit lane flagged by `preview_fray` via `_mm512_mask_blend_epi64(preview_fray, ecdysian_anchor_, _mm512_setzero_si512())` to establish the vacuum state.
5. XORs the neutralized anchor with `somatic` (`_mm512_xor_si512`) and stores it in `ecdysian_anchor_`.

### `execute_silicon_shearing(uint64_t expected_heartbeat) const`
Verifies payload integrity against `expected_heartbeat`:
1. Reconstructs `active_anchor` from `expected_heartbeat` and the current `somatic_vector_` using the same bit-shuffle, `fold_fray`, `mask_blend`, and `xor` sequence as `weave()`.
2. Compares `ecdysian_anchor_` and `active_anchor` per 64-bit lane using `_mm512_cmpneq_epi64_mask` to produce `anchor_diff` (`__mmask8`).
3. Recovers `pure_anchor = _mm512_xor_si512(ecdysian_anchor_, somatic)` and re-runs `_mm512_bitshuffle_epi64_mask(pure_anchor, somatic)` folded via `fold_fray` to produce `ultimate_fray`.
4. Returns `static_cast<uint8_t>(anchor_diff | ultimate_fray)`. A return value of `0x00` indicates integrity; any non-zero value indicates anchor mismatch or payload corruption.

### Concurrency & Hardware Requirements
- Requires AVX-512F and AVX-512BITALG (`_mm512_bitshuffle_epi64_mask`).
- No internal atomics or locks; synchronization of `weave()` and `execute_silicon_shearing()` across cores is the caller's responsibility.

## 4. Public API & Signatures

```cpp
namespace slabflux::net {
    template <typename T>
    class alignas(64) autotelic_chrysalis {
    public:
        constexpr autotelic_chrysalis() noexcept;
        explicit autotelic_chrysalis(const T& payload) noexcept;

        SLAB_FORCE_INLINE static uint8_t fold_fray(__mmask64 mask) noexcept;
        SLAB_FORCE_INLINE void weave(uint64_t chronological_heartbeat) noexcept;
        SLAB_FORCE_INLINE uint8_t execute_silicon_shearing(uint64_t expected_heartbeat) const noexcept;
        SLAB_FORCE_INLINE const T& raw_strand() const noexcept;
    };
}
```

- `autotelic_chrysalis()`: Zero-initializes `somatic_vector_` and `ecdysian_anchor_`.
- `autotelic_chrysalis(const T& payload)`: Copies `payload` into `somatic_payload_` and zero-initializes `ecdysian_anchor_`.
- `fold_fray(mask)`: Collapses a 64-bit mask into an 8-bit lane summary.
- `weave(chronological_heartbeat)`: Binds the payload to `chronological_heartbeat` in `ecdysian_anchor_`.
- `execute_silicon_shearing(expected_heartbeat)`: Returns `0x00` on intact strand/heartbeat match, or non-zero fray signature otherwise.
- `raw_strand()`: Returns a `const T&` reference to `somatic_payload_`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
