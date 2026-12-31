# SlabFlux Net: TLS 13 Handshake (`slabflux/net/tls_13_handshake.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: Zéró-Allokációs TLS 1.3 ClientHello információs blokk.

- Natively decodes a TLS 1.3 ClientHello directly from the QUIC CRYPTO frame

## 2. Declared Symbols
- `struct tls_client_hello_info`
- `class tls_13_handshake_machine`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
