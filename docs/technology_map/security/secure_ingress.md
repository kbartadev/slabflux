# SlabFlux Security: Secure Ingress ([`slabflux/security/secure_ingress.hpp`](../../../include/slabflux/security/secure_ingress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Authenticating incoming wire frames through virtual-dispatched cryptographic wrappers, unaligned header structs, or naive `memcmp` calls introduces false sharing, cache-line splits, and timing side-channel vulnerabilities on high-frequency ingress paths.
- **What It Is For & Where It Fits:** Provides cache-line-padded authentication envelopes (`secure_frame<AlgorithmTraits>`), compile-time algorithm traits (`ed25519_traits`), and the stateless `secure_ingress_validator<Payload, Traits>` wrapping libsodium's detached Ed25519 verification (`crypto_sign_verify_detached`) and constant-time comparison (`sodium_memcmp`). Used at network ingress to authenticate `core::wire_frame_lsn<Payload>` payloads without heap allocation or virtual dispatch.

## 1. Architectural Overview
Namespace: `slabflux::security`

`secure_ingress.hpp` provides compile-time cryptographic trait generation, cache-line-aligned authentication frames, and constant-time ingress verification backed by libsodium (`<sodium.h>`).

- **Role in SlabFlux**: Authenticates `core::wire_frame_lsn<Payload>` ingress frames against detached cryptographic signatures (defaulting to Ed25519) and provides constant-time token comparison.
- **Execution & Memory Model**: Zero-allocation, header-only, force-inlined (`SLAB_FORCE_INLINE`) primitives. `secure_frame<AlgorithmTraits>` pads its layout to an exact multiple of 64 bytes (`alignas(64)`) to prevent false sharing and TLB/cache-line splits during high-frequency verification.

## 2. Data Structures, Memory Layout & Alignment
- `struct ed25519_traits`:
  - `static constexpr std::size_t signature_size = crypto_sign_BYTES` (64 bytes for Ed25519).
  - `static constexpr std::size_t public_key_size = crypto_sign_PUBLICKEYBYTES` (32 bytes for Ed25519).
  - `static constexpr std::size_t ID = 0xED25519`.
- `template <typename AlgorithmTraits> struct alignas(64) secure_frame`:
  - `unsigned char signature[AlgorithmTraits::signature_size]` — detached signature bytes.
  - `unsigned char public_key[AlgorithmTraits::public_key_size]` — signer public key bytes.
  - `uint64_t client_sequence` — client-supplied sequence number.
  - `static constexpr std::size_t RAW_SIZE = AlgorithmTraits::signature_size + AlgorithmTraits::public_key_size + sizeof(uint64_t)` (104 bytes for `ed25519_traits`).
  - `char _padding[(64 - (RAW_SIZE % 64)) % 64]` — compile-time tail padding ensuring `sizeof(secure_frame)` is an exact multiple of 64 bytes (128 bytes for `ed25519_traits`).
- `template <typename Payload, typename Traits = ed25519_traits> class secure_ingress_validator`:
  - Stateless validator class parameterized by `Payload` and cryptographic `Traits`.

## 3. Algorithms, Concurrency & Invariants
- **Detached Signature Verification (`ed25519_traits::verify`)**:
  - Delegates directly to `::crypto_sign_verify_detached(sig, msg, len, pk) == 0`.
- **Constant-Time Token Comparison (`secure_ingress_validator::compare_constant_time`)**:
  - Delegates to `::sodium_memcmp(a, b, len) == 0` to prevent timing side-channel leaks.
- **Frame Authentication (`secure_ingress_validator::is_authentic`)**:
  - Invokes `Traits::verify(sec.signature, reinterpret_cast<const unsigned char*>(&frame.payload), sizeof(Payload), sec.public_key)`.
  - Authenticates the `frame.payload` bytes of `core::wire_frame_lsn<Payload>` with zero branching or virtual dispatch overhead.
- **Invariants**:
  - All functions are `SLAB_FORCE_INLINE` and `noexcept`.
  - Stateless design; safe for concurrent use across threads provided libsodium has been initialized (`sodium_init()`).

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

struct ed25519_traits {
    static constexpr std::size_t signature_size = crypto_sign_BYTES;
    static constexpr std::size_t public_key_size = crypto_sign_PUBLICKEYBYTES;
    static constexpr std::size_t ID = 0xED25519;

    static SLAB_FORCE_INLINE bool verify(const unsigned char* sig, const unsigned char* msg,
                                         std::size_t len, const unsigned char* pk) noexcept;
};

template <typename AlgorithmTraits>
struct alignas(64) secure_frame {
    unsigned char signature[AlgorithmTraits::signature_size];
    unsigned char public_key[AlgorithmTraits::public_key_size];
    uint64_t      client_sequence;
    static constexpr std::size_t RAW_SIZE = ...;
    char _padding[(64 - (RAW_SIZE % 64)) % 64];
};

template<typename Payload, typename Traits = ed25519_traits>
class secure_ingress_validator {
public:
    static SLAB_FORCE_INLINE bool compare_constant_time(const void* a, const void* b, size_t len) noexcept;
    static SLAB_FORCE_INLINE bool is_authentic(const core::wire_frame_lsn<Payload>& frame,
                                               const secure_frame<Traits>& sec) noexcept;
};

} // namespace slabflux::security
```

## 5. Internal Dependencies
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
