# SlabFlux Net: Virtual TLS Socket ([`slabflux/net/virtual_tls_socket.hpp`](../../../include/slabflux/net/virtual_tls_socket.hpp))

## 1. Architectural Overview
Namespace: `slabflux::net`

Off-the-shelf TLS record layers (such as OpenSSL `SSL_write`) rely on heap-allocated BIO chains, virtual dispatch, and extra buffer copies between plaintext application buffers and encrypted socket buffers, degrading tail latency and L1 cache residency. To avoid those costs, this module provides `aes_gcm_128_engine`—a hardware-accelerated AES-NI and PCLMULQDQ AES-128-GCM engine for both TLS 1.3 records and QUIC packets—along with `virtual_tls_socket`, which wraps `virtual_tcp_socket` to encrypt outbound application payloads into a stack-local `tls_record[1500]` buffer and forward them directly through `virtual_tcp_socket::send()` with zero heap allocations.

## 2. Data Structures, Memory Layout & Alignment
- `class alignas(64) aes_gcm_128_engine`:
  - Cache-line-aligned (`alignas(64)`) cryptographic engine holding L1-resident SIMD state:
  - `__m128i rk_[11]` — Expanded AES-128 round keys (10 rounds + initial whitening key).
  - `__m128i h_` — Precomputed and byte-swapped GHASH subkey $H = E_K(0^{128})$.
  - `uint64_t implicit_iv_[2]` — 12-byte traffic IV zero-padded to 16 bytes.
  - `uint64_t sequence_number_{0}` — Monotonic TLS 1.3 record sequence number (incremented per `encrypt_record` call).
- `class virtual_tls_socket`:
  - `virtual_tcp_socket tcp_` — Underlying virtual TCP socket.
  - `aes_gcm_128_engine tx_engine_` — Outbound encryption engine.
  - `aes_gcm_128_engine rx_engine_` — Inbound decryption engine.

## 3. Algorithms, Concurrency & Invariants
- **AES-128 Key Schedule & GHASH Precomputation (`set_key`)**: Expands the 16-byte key into `rk_[0..10]` via `_mm_aeskeygenassist_si128` and `expand_key_step`, computes `h_ = AES_K(0)` reflected via `_mm_shuffle_epi8`, stores the 12-byte IV into `implicit_iv_`, and resets `sequence_number_` to `0`.
- **Galois Field Multiplication (`gfmul`)**: Executes carryless multiplication (`_mm_clmulepi64_si128`) with shift-and-XOR reduction modulo $x^{128} + x^7 + x^2 + x + 1$.
- **TLS 1.3 Record Encryption (`encrypt_record`)**:
  - Constructs the 12-byte nonce by XORing `implicit_iv_[1]` with `__builtin_bswap64(sequence_number_++)`.
  - Sets counter block $J_0$ with counter `1` to precompute `tag_mask = E_K(J_0)`.
  - Authenticates the 5-byte TLS 1.3 record header (`0x17, 0x03, 0x03, len_hi, len_lo` where `len = pt_len + 17`) as AAD.
  - Encrypts `plaintext` plus the trailing 1-byte `inner_type` in 16-byte AES-CTR blocks (starting at counter `2`) and folds each ciphertext block into GHASH.
  - Finalizes GHASH with bit lengths `(5 * 8, (pt_len + 1) * 8)` and writes the 16-byte authentication tag at `ciphertext + pt_len + 1`.
- **QUIC AEAD (`encrypt_quic` / `decrypt_quic`)**:
  - Builds the nonce by XORing `packet_number` (big-endian) into bytes `4..11` of `implicit_iv_`.
  - Processes arbitrary-length `aad` and `plaintext`/`ciphertext` in 16-byte blocks plus remainder padding.
  - `decrypt_quic` rejects `ct_len < 16` immediately and verifies the 16-byte tag in constant time (`uint32_t diff = 0; for (int i = 0; i < 16; ++i) diff |= calc_tag[i] ^ ciphertext[pt_len + i]; return diff == 0;`).
- **Socket Send Path (`virtual_tls_socket::send`)**:
  - Returns `-1` if `!is_established()` or `length > 1400`.
  - Encrypts into a stack-local `alignas(64) char tls_record[1500]` buffer (5-byte header + `length + 1 + 16` bytes) and forwards `5 + cipher_len` bytes to `tcp_.send()`.

## 4. Public API & Signatures
```cpp
namespace slabflux::net {
    class alignas(64) aes_gcm_128_engine {
    public:
        aes_gcm_128_engine() = default;
        void set_key(const uint8_t key[16], const uint8_t iv[12]) noexcept;
        SLAB_FORCE_INLINE void encrypt_block(const uint8_t in[16], uint8_t out[16]) const noexcept;
        SLAB_HOT void encrypt_record(const char* plaintext, size_t pt_len, char* ciphertext, uint8_t inner_type) noexcept;
        SLAB_HOT bool decrypt_quic(const uint8_t* ciphertext, size_t ct_len, uint8_t* plaintext,
                                   const uint8_t* aad, size_t aad_len, uint64_t packet_number) noexcept;
        SLAB_HOT void encrypt_quic(const uint8_t* plaintext, size_t pt_len, uint8_t* ciphertext,
                                   const uint8_t* aad, size_t aad_len, uint64_t packet_number) noexcept;
    };

    class virtual_tls_socket {
    public:
        explicit virtual_tls_socket(virtual_tcp_socket tcp) noexcept;
        void set_traffic_keys(const uint8_t client_key[16], const uint8_t client_iv[12],
                              const uint8_t server_key[16], const uint8_t server_iv[12], bool is_server) noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE bool is_valid() const noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE bool is_established() const noexcept;
        SLAB_HOT ssize_t send(const char* buffer, size_t length) noexcept;
        inline void close() noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/net/virtual_tcp_socket.hpp`](../../../include/slabflux/net/virtual_tcp_socket.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
