# SlabFlux Net: QUIC Engine ([`slabflux/net/quic_engine.hpp`](../../../include/slabflux/net/quic_engine.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** General-purpose user-space QUIC libraries (such as quiche or msquic) rely on dynamic heap allocations per connection, hash tables backed by `std::unordered_map` or mutex-guarded buckets, and branching VarInt parsers that introduce cache misses and allocation jitter on the UDP datagram hot path. In a kernel-bypass stack, those allocations and locks break deterministic latency budgets.
- **What It Is For & Where It Fits:** `quic_engine` is SlabFlux's zero-allocation RFC 9000 QUIC multiplexer and connection state machine. It sits directly on top of `virtual_udp_socket<GatewayType>` (hooking into the `matrix_nexus` UDP handler) and maintains a fixed-size array of cache-line-aligned `quic_transmission_control_block` entries indexed by a lock-free `mpsc_pool`-backed connection-ID hash table, using branchless VarInt decoding and `aes_gcm_128_engine` keys for Initial and 1-RTT packet processing. Use it when encrypted, multiplexed QUIC transport is required over SlabFlux's userspace UDP stack without heap allocation.

## 1. Architectural Overview
Namespace: `slabflux::net`

SlabFlux Zero-Allocation QUIC Multiplexer (RFC 9000). High-speed UDP demultiplexer for QUIC traffic. Natively parses the first byte of an incoming UDP datagram

Hooks directly into the `matrix_nexus` UDP handler.

## 2. Declared Symbols & API
- `struct quic_connection_id`
- `enum class quic_phase`
- `struct quic_transmission_control_block`
- `class quic_engine`
- `struct hash_node`
- `decode_quic_varint()`
- `hash_cid()`
- `lookup_connection()`
- `create_connection()`
- `quic_engine()`
- `process_inbound_quic()`
- `send_1rtt_data()`
- `process_quic_frames()`

## 3. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/net/virtual_udp_socket.hpp`](../../../include/slabflux/net/virtual_udp_socket.hpp)
- [`slabflux/net/virtual_tls_socket.hpp`](../../../include/slabflux/net/virtual_tls_socket.hpp)
- [`slabflux/net/hkdf_sha256.hpp`](../../../include/slabflux/net/hkdf_sha256.hpp)
- [`slabflux/net/tls_13_handshake.hpp`](../../../include/slabflux/net/tls_13_handshake.hpp)
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
- [`slabflux/core/mpsc_pool.hpp`](../../../include/slabflux/core/mpsc_pool.hpp)
