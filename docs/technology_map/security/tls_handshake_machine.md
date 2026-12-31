# SlabFlux Security: TLS Handshake Machine (`slabflux/security/tls_handshake_machine.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::security`: Zero-Allocation TLV Parser for ASN.1 DER structures.

- Zero-Allocation X25519 Montgomery Ladder using AVX-512 IFMA.
- Base Point Multiplication for Ephemeral Key Pair Generation.
- Native C++ BigInt structure for AVX-512 Fallback.
- Zero-Allocation ECDSA P-256 Signature.
- Zero-Allocation ECDSA P-256 Verification.

## 2. Declared Symbols
- `struct asn1_der_decoder`
- `struct x25519_hardware`
- `struct ecdsa_p256_hardware`
- `struct u256`
- `enum class tls_handshake_state`
- `struct tls_session_ticket`
- `struct tls_ticket_vault`
- `struct mtls_policy_engine`
- `struct client_spki_whitelist_internal`
- `struct tls_handshake_context`
- `class tls_handshake_machine`

## 3. Internal Dependencies
- `slabflux/core/ebr_reclamation_queue.hpp`
- `slabflux/core/epoch_manager.hpp`
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/core/mpmc_hybrid_pool.hpp`
- `slabflux/core/thread_context.hpp`
- `slabflux/security/aes_gcm_hardware.hpp`
- `slabflux/security/client_spki_whitelist.hpp`
- `slabflux/security/embedded_certificate.hpp`
- `slabflux/security/hkdf_hardware.hpp`
- `slabflux/security/sha256_hardware.hpp`
