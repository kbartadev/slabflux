# Blueprint: Security Matrix

## 1. Architectural Role
Provides hardware-accelerated cryptographic data-path primitives, branchless memory/egress integrity validation, and zero-allocation client key authorization for `slabflux::security`. Rather than routing hot-path frames through general-purpose TLS libraries or heap-allocated verification structures, these components execute directly on L1-resident SIMD registers (AES-NI, CLMUL, AVX-512 VAES/VPCLMULQDQ, `VPCONFLICTD`, and `VPSHUFBITQMB`) and fixed-capacity static tables.

## 2. Core Components & API Quick-Reference

### `aes_gcm_hardware` & `tls_session_keys`
**Header:** [`aes_gcm_hardware.hpp`](../../../include/slabflux/security/aes_gcm_hardware.hpp)

- `struct alignas(64) tls_session_keys`: Holds `client_write_key[11]` and `server_write_key[11]` (`__m128i` AES-128 round keys), 12-byte IVs (`client_write_iv`, `server_write_iv`), 64-bit sequence counters (`client_seq`, `server_seq`), and `bool active`.
- `struct aes_gcm_hardware::key_table` (`alignas(64)`): Caches `round_keys[11]`, `h_pow[8]` ($H^1..H^8$), `h_pow16[8]` ($H^9..H^{16}$), and under `__VAES__ && __VPCLMULQDQ__ && __AVX512F__ && __AVX512VL__`, `v_h[8]` ($H^{32}..H^1$).
- Key schedule & table initialization:
  - `expand_key(const uint8_t raw_key[16], __m128i round_keys[11]) noexcept`
  - `init_key_table(const uint8_t raw_key[16], key_table& kt) noexcept`
  - `init_key_table_from_round_keys(const __m128i rk[11], key_table& kt) noexcept`
- GHASH & CTR primitives: `key_expansion_step`, `ghash_reduce` (GF($2^{128}$) mod $x^{128}+x^7+x^2+x+1$), `ghash_mul`, `ghash_8blocks`, `aes128_ctr_8blocks`.
- RFC 8446 TLS 1.3 in-place AEAD:
  - `encrypt_in_place(const __m128i* round_keys, const uint8_t* iv, uint64_t sequence_number, char* in_out_buffer, size_t plaintext_length) noexcept` (and `const key_table& kt` overload): encrypts plaintext in place using TLS 1.3 outer record AAD (`23, 3, 3, record_len`) and writes the 16-byte GHASH tag at `in_out_buffer + plaintext_length`.
  - `decrypt_in_place(const __m128i* round_keys, const uint8_t* iv, uint64_t sequence_number, char* in_out_buffer, size_t length) noexcept -> size_t` (and `const key_table& kt` overload): verifies the trailing 16-byte tag in constant time (`_mm_testz_si128`) and returns `length - 16`, or `0` if `length < 16` or authentication fails.

### `autologous_isomorphism<T>`
**Header:** [`autologous_isomorphism.hpp`](../../../include/slabflux/security/autologous_isomorphism.hpp)

- `template <typename T> class alignas(64) autologous_isomorphism`: Requires `sizeof(T) <= 32` and `std::is_trivially_copyable_v<T>`.
- Layout: 256-bit `core_data_` (`uint32_t type_id_` + `uint8_t payload_bytes_[28]`) paired with a 256-bit `echo_chamber_`.
- `explicit autologous_isomorphism(uint32_t type_id, const T& payload) noexcept`
- `void embed_symmetry(uint32_t sequence_clock) noexcept`: Reverses 32-bit lanes (`_MM_SHUFFLE(0, 1, 2, 3)`), XORs with `sequence_clock`, and stores into `echo_chamber_`.
- `T extract_and_decouple(uint32_t sequence_clock, uint32_t& out_type_id) const noexcept`: Validates the 512-bit vector using AVX-512 `_mm512_conflict_epi32` (`VPCONFLICTD`) and lane equality masks against the expected echo; branchlessly sets `out_type_id` to `0` if `validity_mask != 0xFFFF`.

### `autotelic_chrysalis<PayloadType>`
**Header:** [`autotelic_chrysalis.hpp`](../../../include/slabflux/security/autotelic_chrysalis.hpp)

- `template <typename PayloadType> struct alignas(64) autotelic_chrysalis`: Holds `PayloadType payload`, `__m512i ecdysian_anchor`, and `__mmask64 expected_fray`.
- `bool validate_chrysalis() const noexcept`: When `__AVX512BITALG__` is enabled, evaluates `_mm512_bitshuffle_epi64_mask` (`VPSHUFBITQMB`) against `expected_fray`; returns `true` unconditionally if compiled without AVX-512 BITALG.

### `client_spki_whitelist`
**Header:** [`client_spki_whitelist.hpp`](../../../include/slabflux/security/client_spki_whitelist.hpp)

- Static zero-allocation SPKI whitelist (`MAX_WHITELIST_ENTRIES = 512`, `MAX_KEY_LEN = 64`), backed by `alignas(64) whitelist_entry entries_[512]` and `std::atomic<uint32_t> entry_count_{0}`.
- `static void authorize(std::string_view spki_binary) noexcept`: Appends an entry up to `MAX_WHITELIST_ENTRIES` (relaxed atomic increment; silently drops if full).
- `static bool is_authorized(std::string_view spki_binary) noexcept`: Loads `entry_count_` with `memory_order_acquire` and linearly scans entries with `std::memcmp`.

## 3. Integration & Constraints
- **Alignment & ISA**: `tls_session_keys`, `aes_gcm_hardware::key_table`, `autologous_isomorphism`, `autotelic_chrysalis`, and `client_spki_whitelist::whitelist_entry` are all `alignas(64)`. `aes_gcm_hardware` requires AES-NI and PCLMULQDQ, with stitched 256B/512B paths under `__VAES__`, `__VPCLMULQDQ__`, `__AVX512F__`, and `__AVX512VL__`. `autologous_isomorphism` requires AVX-512F/CD (`_mm512_conflict_epi32`).
- **In-Place Buffer Requirement**: `aes_gcm_hardware::encrypt_in_place` writes the 16-byte authentication tag immediately after `plaintext_length`, so the caller's buffer must have at least `plaintext_length + 16` bytes of capacity.
- **Headers & Sibling Docs**:
  - Headers: [`aes_gcm_hardware.hpp`](../../../include/slabflux/security/aes_gcm_hardware.hpp), [`autologous_isomorphism.hpp`](../../../include/slabflux/security/autologous_isomorphism.hpp), [`autotelic_chrysalis.hpp`](../../../include/slabflux/security/autotelic_chrysalis.hpp), [`client_spki_whitelist.hpp`](../../../include/slabflux/security/client_spki_whitelist.hpp)
  - Sibling Docs: [Security Index](security.index.md), [Security Foundation](foundation_security.md), [AES-GCM Hardware](aes_gcm_hardware.md), [Autologous Isomorphism](autologous_isomorphism.md), [Autotelic Chrysalis](autotelic_chrysalis.md), [Client SPKI Whitelist](client_spki_whitelist.md)
