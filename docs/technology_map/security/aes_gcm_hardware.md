# SlabFlux Security: AES GCM Hardware (`slabflux/security/aes_gcm_hardware.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::security`: Hardware AES-128 Key Schedule Generation.

- Fast Galois Hash Reduction.
- In-Place Decryption and Authentication (RFC 8446).
- In-Place Encryption and Authentication (RFC 8446).

## 2. Declared Symbols
- `struct tls_session_keys`
- `struct aes_gcm_hardware`

## 3. Internal Dependencies
- `slabflux/core/endian.hpp`
- `slabflux/core/hot_path_alignment.hpp`
