# Foundation: Security Matrix

## 1. Theoretical & Hardware Foundation
SlabFlux's security subsystem avoids heap allocations, dynamic dispatch, and software lookup tables on critical network and memory paths by leveraging x86-64 hardware acceleration and cache-line-aligned fixed-capacity structures:

- **Hardware-Accelerated TLS 1.3 AES-GCM (`aes_gcm_hardware`):** Implements RFC 8446 in-place AES-128-GCM encryption and authentication using AES-NI (`_mm_aeskeygenassist_si128`, `_mm_aesenc_si128`, `_mm_aesenclast_si128`) and carry-less multiplication (`_mm_clmulepi64_si128`) for bit-reflected $\mathrm{GF}(2^{128})$ GHASH reduction modulo $x^{128} + x^7 + x^2 + x + 1$. When compiled with `__VAES__`, `__VPCLMULQDQ__`, `__AVX512F__`, and `__AVX512VL__`, a precomputed `key_table` caches powers $H^1 \dots H^{32}$ to execute 512-byte double-wave stitched VAES + VPCLMULQDQ loops with a single `ghash_reduce` per 512 bytes, and verifies tags in constant time via `_mm_testz_si128`.
- **Cache-Line Integrity & Egress Validation (`autologous_isomorphism`, `autotelic_chrysalis`):** `autologous_isomorphism<T>` pairs a 256-bit payload with a clock-entangled reflection vector and validates both data and `_mm512_conflict_epi32` collision graphs, revoking `type_id_` to `0` on mismatch. `autotelic_chrysalis<PayloadType>` validates outbound payloads against an `ecdysian_anchor` using AVX-512 BITALG `_mm512_bitshuffle_epi64_mask` (`VPSHUFBITQMB`) when `__AVX512BITALG__` is enabled.
- **Zero-Allocation SPKI Whitelisting (`client_spki_whitelist`):** Stores up to 512 cache-line-aligned public key hashes (`MAX_KEY_LEN = 64`) in a static array with atomic `entry_count_` (`fetch_add(..., relaxed)` on `authorize`, `load(..., acquire)` on `is_authorized`) and linear `std::memcmp` scanning.

## 2. Grounding in Codebase
- [`include/slabflux/security/aes_gcm_hardware.hpp`](../../../include/slabflux/security/aes_gcm_hardware.hpp): `tls_session_keys` (`alignas(64)`), `aes_gcm_hardware::expand_key`, `ghash_reduce`, `ghash_mul`, `key_table`, `init_key_table`, `init_key_table_from_round_keys`, `ghash_8blocks`, `aes128_ctr_8blocks`, `encrypt_in_place`, `decrypt_in_place`.
- [`include/slabflux/security/autologous_isomorphism.hpp`](../../../include/slabflux/security/autologous_isomorphism.hpp): `autologous_isomorphism<T>` (`alignas(64)`, `sizeof(T) <= 32`, `std::is_trivially_copyable_v<T>`), `embed_symmetry`, `extract_and_decouple`.
- [`include/slabflux/security/autotelic_chrysalis.hpp`](../../../include/slabflux/security/autotelic_chrysalis.hpp): `autotelic_chrysalis<PayloadType>` (`alignas(64)`), `ecdysian_anchor`, `expected_fray`, `validate_chrysalis()`.
- [`include/slabflux/security/client_spki_whitelist.hpp`](../../../include/slabflux/security/client_spki_whitelist.hpp): `client_spki_whitelist` (`MAX_WHITELIST_ENTRIES = 512`, `MAX_KEY_LEN = 64`, `whitelist_entry`, `authorize`, `is_authorized`).

## 3. References
1. **Gueron, S.** (2010). *Intel Advanced Encryption Standard (AES) New Instructions Set*.
