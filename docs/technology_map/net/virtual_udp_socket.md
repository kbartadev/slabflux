# SlabFlux Net: Virtual UDP Socket (`slabflux/net/virtual_udp_socket.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: Zero-Allocation Virtual UDP Socket.

- Dispatches a UDP datagram via the Gateway.
- Dispatches an IPv6 UDP datagram via the Gateway.

## 2. Declared Symbols
- `class virtual_udp_socket`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
