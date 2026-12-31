# SlabFlux Net: Virtual TLS Socket (`slabflux/net/virtual_tls_socket.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: Hardware-accelerated AES-128-GCM Cryptographic Engine.

- Natively encrypts a QUIC packet payload with AES-128-GCM.
- Zero-Allocation Virtual TLS 1.3 Socket.

## 2. Declared Symbols
- `class aes_gcm_128_engine`
- `class virtual_tls_socket`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/net/virtual_tcp_socket.hpp`
