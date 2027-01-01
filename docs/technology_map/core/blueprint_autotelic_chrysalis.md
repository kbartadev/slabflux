# Blueprint: autotelic_chrysalis.hpp

**Header:** [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)

## 1. Architectural Role
`autotelic_chrysalis` is an AVX-512 BITALG (`_mm512_bitshuffle_epi64_mask` / `VPSHUFBITQMB`) payload-integrity wrapper in `slabflux::net`. It binds a trivially copyable payload (`<= 64` bytes) to a 64-bit chronological heartbeat inside a 512-bit anchor vector so a reader can verify both heartbeat match and payload integrity in a single SIMD pass.

## 2. Core Components & API Quick-Reference
- **`slabflux::net::autotelic_chrysalis<T>`** (`alignas(64)`):
  - Compile-time constraints: `sizeof(T) <= 64` and `std::is_trivially_copyable_v<T>`.
  - Layout: 512-bit `union { T somatic_payload_; __m512i somatic_vector_; }` and 512-bit `__m512i ecdysian_anchor_`.
  - **Constructors**:
    - `constexpr autotelic_chrysalis() noexcept` — Zero-initializes both vectors.
    - `explicit autotelic_chrysalis(const T& payload) noexcept` — Copies `payload` into `somatic_payload_` and zero-initializes `ecdysian_anchor_`.
  - **Methods**:
    - `SLAB_FORCE_INLINE static uint8_t fold_fray(__mmask64 mask) noexcept` — Folds a 64-bit mask into an 8-bit signature (1 bit per 8-bit lane).
    - `SLAB_FORCE_INLINE void weave(uint64_t chronological_heartbeat) noexcept` — Broadcasts `chronological_heartbeat` across `ecdysian_anchor_`, evaluates `_mm512_bitshuffle_epi64_mask(ecdysian_anchor_, somatic)` and `fold_fray`, zeroes flagged 64-bit lanes via `_mm512_mask_blend_epi64`, and XORs with `somatic`.
    - `SLAB_FORCE_INLINE uint8_t execute_silicon_shearing(uint64_t expected_heartbeat) const noexcept` — Recomputes the expected anchor from `expected_heartbeat` and `somatic`, compares with `ecdysian_anchor_` via `_mm512_cmpneq_epi64_mask`, extracts `pure_anchor = ecdysian_anchor_ ^ somatic`, runs `_mm512_bitshuffle_epi64_mask(pure_anchor, somatic)`, and returns `static_cast<uint8_t>(anchor_diff | ultimate_fray)`. Returns `0x00` when the heartbeat and payload match without corruption.
    - `SLAB_FORCE_INLINE const T& raw_strand() const noexcept` — Returns `const T&` to `somatic_payload_`.

## 3. Integration & Constraints
- **ISA Requirement**: Requires AVX-512F and AVX-512 BITALG (`_mm512_bitshuffle_epi64_mask`).
- **Payload Constraints**: `T` must be trivially copyable and at most 64 bytes; instances are 64-byte aligned for aligned `_mm512_load_si512` operations.
- **Header & Related Docs**:
  - Header: [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
  - Component & Foundation: [`autotelic_chrysalis.md`](autotelic_chrysalis.md), [`foundation_autotelic_chrysalis.md`](foundation_autotelic_chrysalis.md)
