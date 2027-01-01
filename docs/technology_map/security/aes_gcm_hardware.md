# SlabFlux Security: AES GCM Hardware ([`slabflux/security/aes_gcm_hardware.hpp`](../../../include/slabflux/security/aes_gcm_hardware.hpp))

## 1. Architectural Overview
Namespace: `slabflux::security`

General-purpose TLS libraries such as OpenSSL impose heap allocations, virtual-table indirection, kernel/user buffer copies, and generic state-machine overhead on every record. Even when hardware cryptography is available, naive implementations process AES-CTR and GHASH sequentially or derive GHASH powers on the fly, leaving substantial SIMD throughput unused and risking timing side channels or cache misses on the hot data path.

`aes_gcm_hardware` provides zero-allocation, in-place AES-128-GCM authenticated encryption (`encrypt_in_place`) and decryption/verification (`decrypt_in_place`) tailored to the TLS 1.3 (RFC 8446) record layer. Sitting directly beneath `tls_record_layer` and `tls_handshake_machine` in `slabflux::security`, it bypasses OpenSSL and software lookup tables by executing AES-NI, `PCLMULQDQ`, and—when compiled with AVX-512 VAES/VPCLMULQDQ—stitched 512-bit SIMD pipelines with precomputed GHASH powers (`key_table`) directly on caller-owned egress and ingress ring buffers without leaving L1-resident memory.

- **Execution & Memory Model:** All operations are `noexcept` and zero-allocation, operating in-place on caller-provided buffers (`in_out_buffer`). Key schedules and precomputed GHASH powers (`H^1..H^32`) are cache-line aligned (`alignas(64)`).
- **Concurrency Model:** Stateless static methods operating on `const` key schedules / `key_table` instances and per-record sequence numbers; thread-safe across connections when each connection owns its `tls_session_keys` / `key_table`.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) tls_session_keys`
Stores per-session AES-128-GCM state for both directions:
- `__m128i client_write_key[11]` — Expanded AES-128 client write round keys.
- `__m128i server_write_key[11]` — Expanded AES-128 server write round keys.
- `uint8_t client_write_iv[12]` — 96-bit client write IV.
- `uint8_t server_write_iv[12]` — 96-bit server write IV.
- `uint64_t client_seq{0}` — Client record sequence number.
- `uint64_t server_seq{0}` — Server record sequence number.
- `bool active{false}` — Session activation flag.

### `struct aes_gcm_hardware`
Static hardware AES-128-GCM engine containing a nested precomputed key-table structure:

#### `struct alignas(64) key_table`
Precomputed AES-128 round keys and GHASH subkey powers, eliminating per-call `H` derivation and enabling multi-block / double-wave stitched GHASH:
- `__m128i round_keys[11]` — Expanded AES-128 round keys (`0..10`).
- `__m128i h_pow[8]` — Precomputed GHASH powers `H^1 .. H^8`.
- `__m128i h_pow16[8]` — Precomputed GHASH powers `H^9 .. H^16`.
- `__m512i v_h[8]` *(guarded by `#if defined(__VAES__) && defined(__VPCLMULQDQ__) && defined(__AVX512F__) && defined(__AVX512VL__)`)* — Packed 512-bit vectors of `H^32..H^1`: `[0..3] = H^32..H^17`, `[4..7] = H^16..H^1`.

## 3. Algorithms, Concurrency & Invariants
- **Key Expansion (`expand_key`, `key_expansion_step`):**
  - Uses `_mm_aeskeygenassist_si128` with standard AES-128 round constants (`0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1B, 0x36`) to synthesize all 11 round keys inline.
- **GF(2^128) Multiplication & Reduction (`ghash_mul`, `ghash_reduce`):**
  - Implements Intel Algorithm 1 bit-reflected `GF(2^128)` reduction modulo $x^{128} + x^7 + x^2 + x + 1$ using 64-bit carryless multiplication (`_mm_clmulepi64_si128`).
- **Multi-Block & AVX-512 Stitched Pipelines:**
  - **AES-NI + CLMUL fallback:** Processes 8 blocks (128 bytes) per iteration via `aes128_ctr_8blocks` and `ghash_8blocks` (single Galois reduction per 128 bytes).
  - **AVX-512 VAES + VPCLMULQDQ path:**
    - `decrypt_in_place` (both overloads): Processes 256-byte chunks (16 blocks) using 4 ZMM counter/ciphertext registers, then 128-byte chunks.
    - `encrypt_in_place(const key_table&, ...)`: When `plaintext_length >= 512`, executes a **512-byte double-wave stitched loop** (Wave 1: GHASH previous 256B with `H^32..H^17` overlapped with VAES on current `0..255`; Wave 2: GHASH with `H^16..H^1` overlapped with VAES on `256..511`, using `_mm512_ternarylogic_epi64(..., 0x96)` for 3-input XOR), performing only **1 `ghash_reduce` per 512 bytes**. Also includes a 256B stitched loop and 128B loop before handling `< 128B` tails.
- **TLS 1.3 Nonce & AAD Construction (RFC 8446):**
  - 12-byte `iv` is XORed in bytes `[4..11]` with `network_to_host64(sequence_number)`; byte `15` is set to `1` (`J0`).
  - AAD is the 5-byte TLS 1.3 outer record header: `[23, 3, 3, len_hi, len_lo]` (ContentType 23 = Application Data, LegacyVersion `0x0303`, total encrypted record length).
  - GHASH length block encodes AAD bit-length (`5 * 8 = 40` bits) and ciphertext/plaintext bit-length (`len * 8`).
- **Constant-Time Tag Verification & Edge Cases:**
  - `decrypt_in_place` returns `0` immediately if `length < 16` (missing 16-byte authentication tag).
  - Compares `expected_tag` and `actual_tag` via `_mm_xor_si128` + `_mm_testz_si128(diff, diff)`; returns `0` on tag mismatch (forgery), or `ciphertext_len` (`length - 16`) on success.

## 4. Public API & Signatures

### `struct aes_gcm_hardware`
- `SLAB_FORCE_INLINE static __m128i key_expansion_step(__m128i key, __m128i keygened) noexcept`
- `static SLAB_HOT void expand_key(const uint8_t raw_key[16], __m128i round_keys[11]) noexcept`
- `SLAB_FORCE_INLINE static __m128i ghash_reduce(__m128i tmp3, __m128i tmp4, __m128i tmp6) noexcept`
- `SLAB_FORCE_INLINE static __m128i ghash_mul(__m128i a, __m128i b) noexcept`
- `static SLAB_HOT void init_key_table_from_round_keys(const __m128i rk[11], key_table& kt) noexcept`
- `static SLAB_HOT void init_key_table(const uint8_t raw_key[16], key_table& kt) noexcept`
- `SLAB_FORCE_INLINE static __m128i ghash_8blocks(__m128i s, const __m128i c[8], const __m128i h_pow[8]) noexcept`
- `SLAB_FORCE_INLINE static void aes128_ctr_8blocks(__m128i& counter, const __m128i* round_keys, __m128i out_ks[8]) noexcept`
- `SLAB_HOT static size_t decrypt_in_place(const __m128i* round_keys, const uint8_t* iv, uint64_t sequence_number, char* in_out_buffer, size_t length) noexcept`
- `SLAB_HOT static void encrypt_in_place(const __m128i* round_keys, const uint8_t* iv, uint64_t sequence_number, char* in_out_buffer, size_t plaintext_length) noexcept`
- `SLAB_HOT static void encrypt_in_place(const key_table& kt, const uint8_t* iv, uint64_t sequence_number, char* in_out_buffer, size_t plaintext_length) noexcept`
- `SLAB_HOT static size_t decrypt_in_place(const key_table& kt, const uint8_t* iv, uint64_t sequence_number, char* in_out_buffer, size_t length) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
