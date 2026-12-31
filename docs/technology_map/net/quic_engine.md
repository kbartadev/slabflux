# SlabFlux Net: QUIC Engine (`slabflux/net/quic_engine.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: High-speed UDP demultiplexer for QUIC traffic.

- Natively parses the first byte of an incoming UDP datagram
- Encrypts and transmits outbound QUIC 1-RTT application data natively.
- Zero-Allocation parser for decrypted QUIC frames (RFC 9000).

## 2. Declared Symbols
- `struct quic_connection_id`
- `enum class quic_phase`
- `struct quic_transmission_control_block`
- `class quic_engine`
- `struct hash_node`

## 3. Internal Dependencies
- `slabflux/core/endian.hpp`
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/core/mpsc_pool.hpp`
- `slabflux/net/hkdf_sha256.hpp`
- `slabflux/net/tls_13_handshake.hpp`
- `slabflux/net/virtual_tls_socket.hpp`
- `slabflux/net/virtual_udp_socket.hpp`
