# SlabFlux Security: HKDF Hardware ([`slabflux/security/hkdf_hardware.hpp`](../../../include/slabflux/security/hkdf_hardware.hpp))

## 1. Architectural Overview
Namespace: `slabflux::security`

Standard TLS key derivation through OpenSSL (`EVP_PKEY_derive` or `HMAC`) introduces heap allocations, library-call indirection, and cache-line pollution on the handshake path, creating tail-latency jitter in sub-microsecond pipelines.

`hkdf_hardware.hpp` provides zero-allocation, stack-contained HMAC-SHA256 (`hmac_sha256_hardware`) and RFC 5869 / RFC 8446 HKDF primitives (`hkdf_hardware::extract` and `hkdf_hardware::expand_label`) accelerated by Intel SHA-NI hardware instructions via `sha256_state` (`sha256_hardware.hpp`). Used directly by `tls_handshake_machine.hpp`, it derives early, handshake, application traffic, finished, and resumption keys (`HKDF-Extract` and `HKDF-Expand-Label`) directly on the hot path without heap allocations or OpenSSL calls.

- **Execution & Memory Model**: All intermediate key pads (`k`, `ipad`, `opad`), `HkdfLabel` serialization buffers, and expansion message buffers are stack-allocated and aligned to 64-byte cache-line boundaries (`alignas(64)`), keeping key derivation strictly within the L1 data cache.
- **Concurrency Model**: Stateless `static` methods operating exclusively on caller-provided buffers and stack-local state; inherently thread-safe and reentrant with no shared mutable state.

## 2. Data Structures, Memory Layout & Alignment
Both types are stateless utility structs containing only `static` methods:

- `struct hmac_sha256_hardware`:
  - Stack-local buffers inside `compute()`:
    - `alignas(64) uint8_t k[64]` — zero-initialized padded key block (or hashed key digest if `key_len > 64`).
    - `alignas(64) uint8_t ipad[64]` — inner key pad (`k[i] ^ 0x36`).
    - `alignas(64) uint8_t opad[64]` — outer key pad (`k[i] ^ 0x5C`).
    - `uint8_t inner_hash[32]` — intermediate SHA-256 digest of `ipad || msg`.
- `struct hkdf_hardware`:
  - Stack-local buffers inside `extract()`:
    - `const uint8_t zero_salt[32]` — fallback all-zero salt used when `salt_len == 0`.
  - Stack-local buffers inside `expand_label()`:
    - `alignas(64) uint8_t hkdf_label[512]` — serialized RFC 8446 `HkdfLabel` structure.
    - `alignas(64) uint8_t msg[32 + 512 + 1]` — per-iteration HMAC input (`T(i-1) || info || counter`), sized for a 32-byte previous block, up to 512-byte `HkdfLabel`, and 1-byte counter.
    - `uint8_t t[32]` — current iteration output `T(i)`.

## 3. Algorithms, Concurrency & Invariants
- **HMAC-SHA256 (`hmac_sha256_hardware::compute`)**:
  1. **Key Normalization**: If `key_len > 64`, hashes `key` via `sha256_state` into `k` (32-byte digest, remaining 32 bytes remain zero). Otherwise copies `key_len` bytes into `k`.
  2. **Pad Construction**: Computes `ipad[i] = k[i] ^ 0x36` and `opad[i] = k[i] ^ 0x5C` for `i = 0..63`.
  3. **Two-Pass Hash**: Computes `inner_hash = SHA256(ipad || msg)`, then `out = SHA256(opad || inner_hash)`.
- **HKDF-Extract (`hkdf_hardware::extract`)**:
  - Substitutes a 32-byte zero salt if `salt_len == 0`, then evaluates `HMAC-SHA256(salt, ikm)` into `prk[32]`.
- **TLS 1.3 HKDF-Expand-Label (`hkdf_hardware::expand_label`)**:
  - Encodes `HkdfLabel` in network byte order:
    - 2-byte big-endian `length` via `core::endian::host_to_network16(static_cast<uint16_t>(length))`.
    - 1-byte `total_label_len` (`6 + label_len`) followed by `"tls13 "` (`prefix_len = 6`) and `label`.
    - 1-byte `context_len` followed by `context` (if `context_len > 0`).
  - Iteratively computes `T(counter) = HMAC-SHA256(secret, T(counter - 1) || hkdf_label || counter)` starting at `counter = 1` (omitting `T(0)` on the first iteration) and copies `min(length - generated, 32)` bytes per iteration into `out`.
- **Invariants & Bounds**:
  - `secret` is assumed to be 32 bytes (SHA-256 PRK length).
  - `hkdf_label` is fixed at 512 bytes; `6 + label_len` and `context_len` are truncated to `uint8_t` (max 255 each) and must fit within 512 bytes total.
  - All functions are marked `SLAB_HOT` and `noexcept`.

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

struct hmac_sha256_hardware {
    static SLAB_HOT void compute(const uint8_t* key, size_t key_len,
                                 const uint8_t* msg, size_t msg_len,
                                 uint8_t out[32]) noexcept;
};

struct hkdf_hardware {
    static SLAB_HOT void extract(const uint8_t* salt, size_t salt_len,
                                 const uint8_t* ikm, size_t ikm_len,
                                 uint8_t prk[32]) noexcept;

    static SLAB_HOT void expand_label(const uint8_t* secret,
                                      const char* label, size_t label_len,
                                      const uint8_t* context, size_t context_len,
                                      size_t length, uint8_t* out) noexcept;
};

} // namespace slabflux::security
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
- [`slabflux/security/sha256_hardware.hpp`](../../../include/slabflux/security/sha256_hardware.hpp)
