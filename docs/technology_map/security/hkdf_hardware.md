# SlabFlux Security: HKDF Hardware (`slabflux/security/hkdf_hardware.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::security`: Zero-allocation HMAC-SHA256 evaluation.

- RFC 5869 HKDF-Extract.
- RFC 8446 TLS 1.3 HKDF-Expand-Label.

## 2. Declared Symbols
- `struct hmac_sha256_hardware`
- `struct hkdf_hardware`

## 3. Internal Dependencies
- `slabflux/core/endian.hpp`
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/security/sha256_hardware.hpp`
