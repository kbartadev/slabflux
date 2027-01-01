# SlabFlux SECURITY: Autotelic Chrysalis ([`slabflux/security/autotelic_chrysalis.hpp`](../../../include/slabflux/security/autotelic_chrysalis.hpp))

## 1. Architectural Overview
Namespace: `slabflux::security`

Before an outbound payload is transmitted over the wire, silent memory corruption or partial state tearing in egress buffers can propagate invalid data to peers, yet computing full cryptographic MACs or software checksums solely for internal egress sanity verification adds multi-cycle scalar or memory-bound overhead right before transmission.

`autotelic_chrysalis.hpp` implements **Pillar IV: Autotelic Chrysalis**, a single-instruction, hardware-accelerated egress integrity check (`validate_chrysalis()`) based on Indexical Exhaustion. Positioned at the network egress boundary in `slabflux::security`, it applies AVX-512 BITALG bit-level shearing (`VPSHUFBITQMB` via `_mm512_bitshuffle_epi64_mask`) against a precomputed `ecdysian_anchor` and `expected_fray` mask to verify that an outbound payload's bit-level topology matches its expected anchor before serialization or NIC handoff, degrading gracefully to a no-op when compiled without `__AVX512BITALG__`.

## 2. Data Structures & Memory Layout
`template <typename PayloadType> struct alignas(64) autotelic_chrysalis`:

| Member | Type | Purpose |
| :--- | :--- | :--- |
| `payload` | `PayloadType` | Outbound payload subject to egress validation |
| `ecdysian_anchor` | `__m512i` | 512-bit topological shearing selector map |
| `expected_fray` | `__mmask64` | Expected 64-bit sheared output mask |

- The struct is 64-byte aligned (`alignas(64)`) to match cache-line and 512-bit ZMM register boundaries.

## 3. Algorithms & Invariants
- **Hardware-Accelerated Validation (`validate_chrysalis`)**:
  - When compiled with `__AVX512BITALG__`:
    1. Loads 64 bytes starting at `&payload` into a ZMM register via `_mm512_loadu_si512`. (`PayloadType` must therefore be at least 64 bytes or safely readable across a 64-byte span.)
    2. Executes `_mm512_bitshuffle_epi64_mask(v_payload, ecdysian_anchor)` to extract designated bits across the 512-bit crossbar into a 64-bit mask (`live_fray`).
    3. Returns `live_fray == expected_fray`.
  - **Graceful Degradation**: When compiled without `__AVX512BITALG__`, `validate_chrysalis()` is a no-op that unconditionally returns `true`.

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

template <typename PayloadType>
struct alignas(64) autotelic_chrysalis {
    PayloadType payload;
    __m512i ecdysian_anchor;
    __mmask64 expected_fray;

    SLAB_FORCE_INLINE bool validate_chrysalis() const noexcept;
};

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — Provides `SLAB_FORCE_INLINE`.
