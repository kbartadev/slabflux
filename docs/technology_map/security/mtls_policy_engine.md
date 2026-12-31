# SlabFlux Security: mTLS Policy Engine (`slabflux/security/mtls_policy_engine.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::security`: Static Policy Engine for mTLS Enforcement.

- Adds a network/mask pair to the mandatory mTLS enforcement list.
- Evaluates if a given source IP requires a client certificate.

## 2. Declared Symbols
- `class mtls_policy_engine`
- `struct subnet_rule`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
