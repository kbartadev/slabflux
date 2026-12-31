# SlabFlux Net: Virtual TCP Acceptor (`slabflux/net/virtual_tcp_acceptor.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: Polls for natively established connections bridging the gateway to L7 handlers.

## 2. Declared Symbols
- `class virtual_tcp_acceptor`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/core/spsc_ring_conduit.hpp`
- `slabflux/net/tcp_transmission_control_block.hpp`
- `slabflux/net/virtual_tcp_socket.hpp`
