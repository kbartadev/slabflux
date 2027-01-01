# SLABFLUX Security Technology Map: Index

## Why This Subsystem Exists
General-purpose TLS libraries, software lookup tables, RTTI, and OS-level exception logging introduce heap allocations, branch mispredictions, cache thrashing, and kernel traps that violate sub-microsecond latency budgets. The Security subsystem replaces these with hardware-accelerated SIMD cryptography (AES-NI, SHA-NI, VAES, AVX-512), zero-allocation TLS 1.3 and mTLS primitives, and asymmetric hardware-backed memory defense.

## How It Fits Into SlabFlux
The Security subsystem (`slabflux::security`) operates across two complementary planes: the **Cryptographic Transport Plane** (terminating TLS 1.3 handshakes, record framing, in-place AES-128-GCM, and X.509/SPKI/mTLS authorization between `net::tcp_gateway` and Layer 7 parsers) and the **Quintipartite Memory Defense Plane** (enforcing boundary integrity across ingress, in-transit conduits, at-rest storage, compute loops, egress, and out-of-band LBR/MSR telemetry).

## 1. Hardware Cryptography
- [Blueprint: Security Constraints](./blueprint_security.md) — Quick-reference for `aes_gcm_hardware`, `tls_session_keys`, and `autologous_isomorphism<T>` APIs and memory layouts.
- [Foundation: Security Constraints](./foundation_security.md) — Theoretical and hardware foundation for AES-NI/VAES TLS 1.3 AEAD, AVX-512 integrity validation, and static SPKI whitelisting.

## 2. Components & Additional References
- [Autologous Isomorphism Docs](./autologous_isomorphism.md) | [Foundation](./autologous_isomorphism_foundation.md) — Lock-free 64-byte envelope (`autologous_isomorphism`) binding a payload and `type_id` to a `sequence_clock` via AVX-512 `VPCONFLICTD` for in-transit conduit integrity.
- [Bimodal Integrity Shield Docs](./bimodal_integrity_shield.md) — Documents `bimodal_shield_wiring`, pairing Tier 1 SRF validation on I/O ingress with Tier 2 ACI wrapping across the compute conduit.
- [Kinetic Inscription Docs](./kinetic_inscription.md) — Architectural rationale for zero-cycle fault telemetry using Intel Last Branch Record (LBR) hardware MSRs instead of kernel logging.
- [Memory Defense Architecture Docs](./memory_defense_architecture.md) — High-level overview and topology diagram of SlabFlux's multi-tiered hardware-accelerated memory defense layers.
- [Panoptic Reticle Foundation](./panoptic_reticle_foundation.md) — Out-of-band telemetry and integrity verifier (`panoptic_reticle`) reading LBR MSR `0x6C0`, checking `mincore` page residency, and hashing executable text via CRC32.
- [Quintipartite Memory Defense Docs](./quintipartite_memory_defense.md) | [Foundation](./quintipartite_memory_defense_foundation.md) — Specification of the five-pillar asymmetric boundary defense model and its Sovereign Performance Contract.
- [Semiotic Tapestry Docs](./semiotic_tapestry.md) — `mmap`-backed W^X `RET` (`0xC3`) sled (`semiotic_tapestry`) encoding `(error_code, lsn)` anomalies into indirect `CALL` instruction pointers for LBR capture.

## Source-Aligned Header Docs
- [AES GCM Hardware Docs](./aes_gcm_hardware.md) — Zero-allocation RFC 8446 TLS 1.3 in-place AES-128-GCM engine (`aes_gcm_hardware`) using AES-NI, CLMUL, and optional AVX-512 VAES/VPCLMULQDQ.
- [Client SPKI Whitelist Docs](./client_spki_whitelist.md) — Static 512-entry, cache-line-aligned Subject Public Key Info whitelist (`client_spki_whitelist`) for zero-allocation TLS client authorization.
- [Embedded Certificate Docs](./embedded_certificate.md) — Zero-syscall accessor (`embedded_certificate`) exposing `.rodata`-linked DER X.509 server and client certificates via `std::string_view`.
- [HKDF Hardware Docs](./hkdf_hardware.md) — Stack-aligned, SHA-NI-accelerated HMAC-SHA256 (`hmac_sha256_hardware`) and RFC 5869/8446 HKDF (`hkdf_hardware`) key derivation primitives.
- [mTLS Policy Engine Docs](./mtls_policy_engine.md) — Static 128-rule IPv4 subnet policy table (`mtls_policy_engine`) determining whether incoming connections require mutual TLS client authentication.
- [Secure Ingress Docs](./secure_ingress.md) — Libsodium-backed Ed25519 detached signature verifier (`secure_ingress_validator`) and 64-byte-padded `secure_frame` for constant-time ingress authentication.
- [SHA-256 Hardware Docs](./sha256_hardware.md) — Intel SHA-NI intrinsic SHA-256 compression engine (`sha256_hardware`, `sha256_state`) operating directly in XMM registers.
- [TLS Handshake Machine Docs](./tls_handshake_machine.md) — Zero-allocation TLS 1.3 handshake state machine (`tls_handshake_machine`), ASN.1 DER TLV parser, and AVX-512 IFMA X25519 ladder.
- [TLS Record Extractor Docs](./tls_record_extractor.md) — Zero-copy TLS 1.3 record framing parser (`tls_record_extractor`) extracting headers and ciphertext `std::string_view` slices from TCP stream windows.
- [TLS Record Layer Docs](./tls_record_layer.md) — HugePage-backed session registry (`tls_crypto_registry`) and L4-to-L7 TLS 1.3 termination middlebox (`tls_record_layer`).
- [X.509 Validator Docs](./x509_validator.md) — Asynchronous SPSC-queued X.509 certificate chain validator (`x509_validator`) offloading verification to a dedicated background thread.

## Additional Components
- [Autotelic Chrysalis Docs](./autotelic_chrysalis.md) — Pillar IV egress integrity check (`autotelic_chrysalis`) applying AVX-512 BITALG `VPSHUFBITQMB` bit-shuffling against an anchor mask before outbound transmission.
- [Judge Docs](./judge.md) — Stateless lock-step verifier (`judge`) comparing dual-core `core::integrity_seal` values and clearing `running` on mismatch.
- [MDL State Array Docs](./mdl_state_array.md) — AVX2/FMA `minkowski_state_matrix<float, Capacity>` pairing data vectors with negated-product parity vectors for branchless at-rest bit-flip detection.
- [Minkowski Lattice Docs](./minkowski_lattice.md) — Pillar III at-rest memory defense (`mdl_state_array`) enforcing Light-Cone parity and hardware zero-masking (Lorentz Subsumption) on corrupted lanes.
- [Sovereign Signal Docs](./sovereign_signal.md) — Pillar I ingress gate (`sovereign_signal`) folding origin signature, timestamp, and 64-byte payload via AVX-512 VNNI `_mm512_dpbusds_epi32`.
