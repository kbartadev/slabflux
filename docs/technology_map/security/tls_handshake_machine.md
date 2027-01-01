# SlabFlux Security: TLS Handshake Machine ([`slabflux/security/tls_handshake_machine.hpp`](../../../include/slabflux/security/tls_handshake_machine.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard TLS stacks rely on heap-allocated ASN.1 parsers, dynamic session-ticket structures, and scalar big-integer arithmetic that suffer from allocation jitter, carry-chain stalls to memory, and lock contention on shared ticket stores. On a core-pinned, zero-allocation network reactor, these overheads break deterministic latency bounds during TLS 1.3 handshakes and key rotation.
- **What It Is For & Where It Fits:** `tls_handshake_machine.hpp` implements SlabFlux's zero-allocation TLS 1.3 handshake state machine (`tls_handshake_machine`), bounds-checked `asn1_der_decoder`, AVX-512 IFMA `x25519_hardware` key exchange, `ecdsa_p256_hardware` signing/verification, `tls_ticket_vault`, and `mtls_policy_engine`. It is driven by `tls_record_layer` for handshake records and temporal maintenance (`NewSessionTicket`, `KeyUpdate`, ticket scavenging), composing `sha256_hardware`, `hkdf_hardware`, `aes_gcm_hardware`, `client_spki_whitelist`, and `embedded_certificate`.

## 1. Architectural Overview
Namespace: `slabflux::security`

Zero-Allocation TLS 1.3 Handshake State Machine. Zero-Allocation TLV Parser for ASN.1 DER structures. Zero-Allocation X25519 Montgomery Ladder using AVX-512 IFMA.

Provides safe, bounds-checked forward traversal through cryptographic certificates without heap allocations. Executes Radix-52 big integer arithmetic strictly within ZMM registers. Utilizes `vpmadd52luq` and `vpmadd52huq` instructions to natively evaluate scalar multiplications without CPU carry-chain stalls to RAM.

## 2. Declared Symbols & API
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
- `constexpr MASK52`
- `read_tlv()`
- `expect_tag()`
- `scalarmult()`
- `scalarmult_base()`
- `load_be()`
- `store_be()`
- `sw_mod_inv()`
- `sw_mod_mul()`
- `sw_twin_mult()`
- `sign()`
- `verify()`
- `append_u8()`
- `append_u16()`
- `append_u24()`
- `append_bytes()`
- `store()`
- `lookup()`
- `scavenge()`
- `sweep_expired()`
- `enforce_for_subnet()`
- `requires_mtls()`
- `authorize()`
- `is_authorized()`
- `rotate_keys()`
- `generate_key_update()`

## 3. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/mpmc_hybrid_pool.hpp`](../../../include/slabflux/core/mpmc_hybrid_pool.hpp)
- [`slabflux/core/epoch_manager.hpp`](../../../include/slabflux/core/epoch_manager.hpp)
- [`slabflux/core/ebr_reclamation_queue.hpp`](../../../include/slabflux/core/ebr_reclamation_queue.hpp)
- [`slabflux/security/client_spki_whitelist.hpp`](../../../include/slabflux/security/client_spki_whitelist.hpp)
- [`slabflux/security/aes_gcm_hardware.hpp`](../../../include/slabflux/security/aes_gcm_hardware.hpp)
- [`slabflux/security/sha256_hardware.hpp`](../../../include/slabflux/security/sha256_hardware.hpp)
- [`slabflux/security/hkdf_hardware.hpp`](../../../include/slabflux/security/hkdf_hardware.hpp)
- [`slabflux/security/embedded_certificate.hpp`](../../../include/slabflux/security/embedded_certificate.hpp)
- [`slabflux/core/thread_context.hpp`](../../../include/slabflux/core/thread_context.hpp)
