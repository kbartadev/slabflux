# SlabFlux Security: SHA-256 Hardware (`slabflux/security/sha256_hardware.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::security`: Intel SHA-NI 64-byte Block Compressor.

- Statically calculates the ultimate RFC padding payload.
- Stateful wrapper for continuous SHA-256 updates.

## 2. Declared Symbols
- `struct sha256_hardware`
- `struct sha256_state`

## 3. Internal Dependencies
- `slabflux/core/endian.hpp`
- `slabflux/core/hot_path_alignment.hpp`
