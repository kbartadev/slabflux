# SlabFlux Net: TLS 1.3 Handshake ([`slabflux/net/tls_13_handshake.hpp`](../../../include/slabflux/net/tls_13_handshake.hpp))

## 1. Architectural Overview
Namespace: `slabflux::net`

General-purpose TLS libraries allocate heap buffers, copy extension payloads, and build intermediate structures when decoding `ClientHello` messages, introducing allocator jitter and cache pollution at high connection-setup rates. To eliminate that overhead, `tls_13_handshake_machine` provides a stateless, cache-line-aligned (`alignas(64)`) zero-allocation parser for TLS 1.3 `ClientHello` payloads carried in QUIC `CRYPTO` frames or TCP streams. Rather than copying handshake fields, it decodes `ClientHello` messages in place and populates `tls_client_hello_info` with bounds-checked pointers (`random`, `session_id`, `cipher_suites`, `key_share`, `supported_versions`, `sni`) directly aliasing the caller's ingress buffer, allowing downstream handshake logic to inspect extensions while preserving L1 cache locality at multi-million-parses-per-second throughput.

## 2. Data Structures, Memory Layout & Alignment
- `struct tls_client_hello_info`: Zero-copy view into a decoded `ClientHello` payload.
  - `const uint8_t* random{nullptr}` — Pointer to the 32-byte client random.
  - `const uint8_t* session_id{nullptr}` / `uint8_t session_id_len{0}` — Legacy session ID slice.
  - `const uint8_t* cipher_suites{nullptr}` / `uint16_t cipher_suites_len{0}` — Offered cipher suites list.
  - `const uint8_t* key_share{nullptr}` / `uint16_t key_share_len{0}` — Raw payload of extension `51` (`key_share`).
  - `const uint8_t* supported_versions{nullptr}` / `uint8_t supported_versions_len{0}` — Version list from extension `43` (`supported_versions`).
  - `const uint8_t* sni{nullptr}` / `uint16_t sni_len{0}` — Hostname bytes from extension `0` (`server_name`).
- `class alignas(64) tls_13_handshake_machine`: Stateless, cache-line-aligned parser class (`alignas(64)`) with a defaulted constructor.

## 3. Algorithms, Concurrency & Invariants
`process_client_hello()` is `const noexcept` and stateless, making it safe for concurrent or per-core invocation without synchronization:
- Validates the 4-byte TLS handshake header (`len >= 4`, `msg_type == 1` for `ClientHello`, and `msg_len + 4 <= len`).
- Verifies at least 34 bytes remain for the 2-byte legacy version (TLS 1.2 marker, skipped) and 32-byte `random`.
- Bounds-checks `session_id_len`, `cipher_suites_len` (2-byte big-endian length), and `comp_methods_len` before advancing.
- If `ptr == end` after compression methods, returns `true` (no extensions present).
- Otherwise, bounds-checks the 2-byte `ext_total_len` and walks each `(ext_type, ext_len)` tuple:
  - Type `0` (SNI): Extracts `host_name` (`ptr[2] == 0`) when `ext_len > 5` and `5u + sni_len <= ext_len`.
  - Type `43` (Supported Versions): Extracts `supported_versions_len = ptr[0]` and `supported_versions = ptr + 1` when `ext_len >= 1` and `1u + ptr[0] <= ext_len`.
  - Type `51` (Key Share): Captures `key_share_len = ext_len` and `key_share = ptr`.
- Any length underflow or boundary overflow immediately returns `false` using `SL_EXPECT_FALSE` branch hints.
- **Lifetime invariant**: Pointers written to `out_info` alias `crypto_payload` and remain valid only while the underlying packet buffer is retained.

## 4. Public API & Signatures
```cpp
namespace slabflux::net {
    struct tls_client_hello_info { ... };

    class alignas(64) tls_13_handshake_machine {
    public:
        tls_13_handshake_machine() = default;

        SLAB_HOT bool process_client_hello(
            const uint8_t* crypto_payload,
            size_t len,
            tls_client_hello_info& out_info
        ) const noexcept;
    };
}
```
- `process_client_hello`: Parses a TLS 1.3 `ClientHello` from `crypto_payload[0..len)` into `out_info`. Returns `true` on valid structure, `false` on any length or message-type anomaly.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
