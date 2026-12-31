# SlabFlux Security: TLS Record Layer (`slabflux/security/tls_record_layer.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::security`: TCP Byte-Stream Ingress Bridge.

## 2. Declared Symbols
- `struct tls_session_block`
- `class tls_crypto_registry`
- `class tls_record_layer`

## 3. Internal Dependencies
- `slabflux/net/tcp_gateway.hpp`
- `slabflux/net/virtual_tcp_socket.hpp`
- `slabflux/platform/os.hpp`
- `slabflux/security/tls_handshake_machine.hpp`
