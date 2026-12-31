# SlabFlux Security: Client SPKI Whitelist (`slabflux/security/client_spki_whitelist.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::security`: Zero-allocation SPKI (Subject Public Key Info) Whitelist.

- Registers a binary SPKI string as authorized.
- Verifies if the provided key hash exists in the ignition whitelist.

## 2. Declared Symbols
- `class client_spki_whitelist`
- `struct whitelist_entry`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
