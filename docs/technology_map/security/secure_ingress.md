# SlabFlux Security: Secure Ingress (`slabflux/security/secure_ingress.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::security`: Compile-Time Cryptographic Trait Generator.

- Synthesized Secure Frame.
- Constant-time evaluation for security tokens.
- Synthesized Authentication Pulse.

## 2. Declared Symbols
- `struct ed25519_traits`
- `struct secure_frame`
- `class secure_ingress_validator`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/core/wire_frame_lsn.hpp`
