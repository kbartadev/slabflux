# SlabFlux SECURITY: Sovereign Signal ([`slabflux/security/sovereign_signal.hpp`](../../../include/slabflux/security/sovereign_signal.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Running multi-step protocol parsing or full cryptographic authentication on every incoming wire frame introduces branch misprediction and multi-cycle latency on the network ingress hot path. When an engine needs an immediate structural sanity check before dispatching a frame, software-only validation adds avoidable per-packet overhead.
- **What It Is For & Where It Fits:** `sovereign_signal.hpp` implements Symplectic Resonance Fencing (SRF), a hardware-accelerated ingress validation gate in `slabflux::security`. It folds `origin_signature`, `temporal_timestamp`, and the first 64 bytes of `payload` in a single AVX-512 VNNI dot-product instruction (`_mm512_dpbusds_epi32`) and compares all 16 32-bit lanes against a handshake-established `expected_resonance`, allowing AVX-512 VNNI targets to reject torn or injected frames at the ingress boundary before downstream processing.

## 1. Architectural Overview
Namespace: `slabflux::security`

`sovereign_signal.hpp` implements **Pillar I: Symplectic Resonance Fencing (SRF)**, a hardware-accelerated network ingress validation gate. It folds an origin signature, temporal timestamp, and 64-byte payload header in a single AVX-512 VNNI dot-product instruction (`_mm512_dpbusds_epi32`) and compares the resulting 16-lane signature against a handshake-established `expected_resonance`.

## 2. Data Structures & Memory Layout
`template <typename PayloadType> struct alignas(64) sovereign_signal`:

| Member | Type | Purpose |
| :--- | :--- | :--- |
| `origin_signature` | `uint32_t` | Sender identity signature |
| `temporal_timestamp` | `uint32_t` | Temporal epoch/timestamp tag |
| `payload` | `PayloadType` | Incoming wire payload (first 64 bytes folded during validation) |
| `expected_resonance` | `__m512i` | Pre-calculated 512-bit symplectic signature from handshake |

- The struct is 64-byte aligned (`alignas(64)`) to align with cache lines and ZMM vector registers.

## 3. Algorithms & Invariants
- **VNNI Resonance Validation (`validate_resonance`)**:
  1. Entangles metadata into all 16 32-bit lanes: `v_meta = _mm512_set1_epi32(static_cast<int32_t>(origin_signature ^ temporal_timestamp))`.
  2. Loads 64 bytes starting at `&payload` via `_mm512_loadu_si512`. (`PayloadType` must provide at least 64 readable bytes.)
  3. Computes the VNNI saturating 8-bit dot-product accumulation: `v_resonance = _mm512_dpbusds_epi32(_mm512_setzero_si512(), v_meta, v_payload)`.
  4. Compares all 16 32-bit lanes against `expected_resonance` via `_mm512_cmpeq_epi32_mask(v_resonance, expected_resonance)`.
  5. Returns `match_mask == 0xFFFF`, requiring all 16 lanes to match exactly.

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

template <typename PayloadType>
struct alignas(64) sovereign_signal {
    uint32_t origin_signature;
    uint32_t temporal_timestamp;
    PayloadType payload;
    __m512i expected_resonance;

    SLAB_FORCE_INLINE bool validate_resonance() const noexcept;
};

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — Provides `SLAB_FORCE_INLINE`.
