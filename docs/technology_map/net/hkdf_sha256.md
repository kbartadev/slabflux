# SlabFlux Net: HKDF SHA-256 ([`slabflux/net/hkdf_sha256.hpp`](../../../include/slabflux/net/hkdf_sha256.hpp))

## 1. Architectural Overview

General-purpose cryptographic libraries (such as OpenSSL EVP) allocate context objects on the heap, invoke virtual or function-pointer dispatch per hash operation, and pull in heavy runtime dependencies—introducing allocator jitter, cache pollution, and avoidable cross-translation-unit call overhead on low-latency handshake paths. Within `slabflux::net`, this component provides self-contained, stack-allocated SHA-256, HMAC-SHA256, HKDF-Extract, HKDF-Expand, and TLS 1.3 `HKDF-Expand-Label` primitives with zero heap allocations or external library dependencies.

Used by `slabflux::net::quic_engine` and TLS 1.3 handshake key-schedule paths to derive initial, handshake, and traffic keys directly on stack buffers, the implementation pairs an `alignas(64)` `sha256_engine` for cache-line alignment with a stateless `hkdf_sha256` utility class whose purely static methods are safe for concurrent per-connection handshake use without shared mutable state.

## 2. Data Structures, Memory Layout & Alignment

### `class alignas(64) sha256_engine`
- **Private Fields**:
  - `uint32_t state[8]` — 256-bit SHA-256 chaining state (`H0..H7`).
  - `uint8_t buffer[64]` — 512-bit (64-byte) message block accumulation buffer.
  - `uint32_t datalen` — Current byte count in `buffer` (`0..63`).
  - `uint64_t bitlen` — Total processed message length in bits (excluding the final partial block until `finalize`).
  - `static constexpr uint32_t k[64]` — Standard FIPS 180-4 SHA-256 round constants.
- **Private Helpers**:
  - `rotr(x, n)`, `ch(x, y, z)`, `maj(x, y, z)`, `sig0(x)`, `sig1(x)`, `ep0(x)`, `ep1(x)`, `transform()`.

### `class hkdf_sha256`
Stateless utility class providing static HMAC-SHA256 and HKDF-SHA256 operations.

## 3. Algorithms, Concurrency & Invariants
1. **SHA-256 (`init`, `update`, `finalize`)**:
   - `init()` loads standard FIPS 180-4 IVs and resets `datalen = 0`, `bitlen = 0`.
   - `update()` streams bytes into `buffer`, invoking `transform()` and adding `512` to `bitlen` whenever `datalen == 64`.
   - `finalize()` appends `0x80`, pads with `0x00` to byte 56 (or flushes a 64-byte block and pads a new block if `datalen >= 56`), appends `bitlen` as a big-endian 64-bit integer in `buffer[56..63]`, runs `transform()`, and serializes `state[0..7]` big-endian into `hash[32]`.
2. **HMAC-SHA256 (`hmac`)**:
   - Keys longer than 64 bytes are hashed via `sha256_engine` to 32 bytes (zero-padded to 64); shorter keys are zero-padded to 64 bytes.
   - Computes `H((k ^ opad) || H((k ^ ipad) || data))` using `0x36` (`k_ipad`) and `0x5c` (`k_opad`).
3. **HKDF-Extract (`extract`)**:
   - If `salt_len == 0`, substitutes a 32-byte zeroed `empty_salt` and computes `hmac(salt, salt_len, ikm, ikm_len, prk)`.
4. **HKDF-Expand (`expand`)**:
   - Precomputes `k_ipad[64]` and `k_opad[64]` from `prk[32]`.
   - Iteratively computes $T(i) = \text{HMAC-SHA256}(\text{PRK}, T(i-1) \parallel \text{info} \parallel i)$ for `counter` starting at `1` (omitting $T(0)$ on the first iteration) until `L` bytes are written to `okm`.
5. **TLS 1.3 `HKDF-Expand-Label` (`expand_label`)**:
   - Encodes `HkdfLabel` into a 512-byte stack buffer `hkdf_label`:
     - 2-byte big-endian length `L`
     - 1-byte label length `6 + label_len` followed by `"tls13 "` + `label`
     - 1-byte `context_len` followed by `context` bytes (if `context_len > 0`)
   - Delegates to `expand(prk, hkdf_label, offset, okm, L)`.

## 4. Public API & Signatures
### `sha256_engine`
- `void init()`
- `void update(const uint8_t* data, size_t len)`
- `void finalize(uint8_t hash[32])`

### `hkdf_sha256`
- `static void hmac(const uint8_t* key, size_t key_len, const uint8_t* data, size_t data_len, uint8_t out[32])`
- `static void extract(const uint8_t* salt, size_t salt_len, const uint8_t* ikm, size_t ikm_len, uint8_t prk[32])`
- `static void expand(const uint8_t prk[32], const uint8_t* info, size_t info_len, uint8_t* okm, size_t L)`
- `static void expand_label(const uint8_t prk[32], const char* label, const uint8_t* context, size_t context_len, uint8_t* okm, size_t L)`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
