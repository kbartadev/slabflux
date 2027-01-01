# Foundation: autotelic_chrysalis.hpp

**Header:** [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)

## 1. Theoretical & Hardware Foundation
`autotelic_chrysalis` implements a fixed-width, 512-bit integrity envelope designed to validate trivially copyable payloads (`<= 64` bytes) in-register using AVX-512 BITALG instructions:

- **512-Bit Register Co-Location**: By unioning a trivially copyable payload `T` (`sizeof(T) <= 64`) with an `__m512i` vector (`somatic_vector_`) alongside a 512-bit `ecdysian_anchor_`, the entire envelope aligns to a 64-byte cache line (`alignas(64)`) and loads directly into ZMM registers.
- **Bit-Shuffle Shearing (`VPSHUFBITQMB`)**: `_mm512_bitshuffle_epi64_mask` (`VPSHUFBITQMB`) uses each byte of a control vector as a bit-selector index into the corresponding 64-bit quadword of a source vector, yielding a 64-bit mask (`__mmask64`).
- **Branchless 8-Bit Fray Folding**: `fold_fray(__mmask64)` reduces each 8-bit lane of the 64-bit shuffle mask into a single bit of an 8-bit `uint8_t` fray signature. Combining `anchor_diff` (`_mm512_cmpneq_epi64_mask`) with `ultimate_fray` produces `0x00` when both the heartbeat anchor and payload match, and a non-zero 8-bit index otherwise.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::net::autotelic_chrysalis<T>` (`alignas(64)`):
    - Compile-time constraints: `static_assert(sizeof(T) <= 64)` and `static_assert(std::is_trivially_copyable_v<T>)`.
    - Fields: union `{ T somatic_payload_; __m512i somatic_vector_; }` and `__m512i ecdysian_anchor_`.
    - `fold_fray(__mmask64 mask)`: maps each 8-bit byte-group of `mask` to bits `0..7` of a `uint8_t`.
    - `weave(uint64_t chronological_heartbeat)`: broadcasts `chronological_heartbeat` via `_mm512_set1_epi64`, loads `somatic_vector_` via `_mm512_load_si512`, computes `_mm512_bitshuffle_epi64_mask(ecdysian_anchor_, somatic)`, folds via `fold_fray`, zeroes selected quadwords via `_mm512_mask_blend_epi64`, and XORs with `somatic` via `_mm512_xor_si512`.
    - `execute_silicon_shearing(uint64_t expected_heartbeat)`: recomputes the expected anchor for `expected_heartbeat`, checks equality with `_mm512_cmpneq_epi64_mask(ecdysian_anchor_, active_anchor)`, recovers `pure_anchor = _mm512_xor_si512(ecdysian_anchor_, somatic)`, evaluates `_mm512_bitshuffle_epi64_mask(pure_anchor, somatic)`, and returns `static_cast<uint8_t>(anchor_diff | ultimate_fray)`.
    - `raw_strand()`: returns `const T&` to `somatic_payload_`.

## 3. References
1. Fowler, Martin. "Event Sourcing", martinfowler.com, 2005.
