# SlabFlux Net: Raw UDP IPv6 Frame ([`slabflux/net/raw_udp_ipv6_frame.hpp`](../../../include/slabflux/net/raw_udp_ipv6_frame.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Beyond the syscall and kernel-copy overhead of standard POSIX UDP sockets, an Ethernet II + IPv6 + UDP header totals 62 wire bytes—two bytes short of a 64-byte L1 cache line. Naive packed overlays without alignment padding cause arrays or consecutive header slots to straddle cache-line boundaries, degrading L1 cache efficiency during high-rate packet processing.
- **What It Is For & Where It Fits:** `raw_udp_ipv6_frame` maps the 62-byte Ethernet II + IPv6 + UDP header plus 2 bytes of explicit trailing padding into a single `alignas(64)` 64-byte struct. User-space networking components such as `tcp_gateway` and raw DPDK/DMA UDP handlers overlay `raw_udp_ipv6_frame*` onto packet buffers for zero-copy header parsing and construction with guaranteed L1 cache-line alignment. Use it on IPv6 UDP kernel-bypass paths where 64-byte cache-line isolation is needed.

## 1. Architectural Overview
- **Namespace:** `slabflux::net`
- **Role in SlabFlux:** Provides a stateless, flat, byte-packed physical memory map for an Ethernet II / IPv6 / UDP datagram header. Designed for zero-copy packet header inspection and construction over raw DMA buffers with L1 cache-line alignment.
- **Execution & Concurrency Model:** Pure POD layout type; stateless and thread-safe across immutable RX buffers or thread-local TX buffers.

## 2. Data Structures, Memory Layout & Alignment
### `struct alignas(64) raw_udp_ipv6_frame`
Packed under `#pragma pack(push, 1)` with `alignas(64)` for L1 cache-line isolation, totaling exactly 64 bytes (14-byte Ethernet II + 40-byte IPv6 + 8-byte UDP + 2-byte trailing pad):

| Offset | Size | Field | Layer | Description |
| :--- | :--- | :--- | :--- | :--- |
| 0 | 6 | `uint8_t dest_mac[6]` | Layer 2 (Ethernet II) | Destination MAC address |
| 6 | 6 | `uint8_t src_mac[6]` | Layer 2 (Ethernet II) | Source MAC address |
| 12 | 2 | `uint16_t eth_type` | Layer 2 (Ethernet II) | EtherType (`0x86DD` in network byte order for IPv6) |
| 14 | 4 | `uint32_t ipv6_flow` | Layer 3 (IPv6) | Version (4b), Traffic Class (8b), and Flow Label (20b) |
| 18 | 2 | `uint16_t ipv6_plen` | Layer 3 (IPv6) | Payload length (UDP header + data) |
| 20 | 1 | `uint8_t ipv6_nxt` | Layer 3 (IPv6) | Next Header (`17` for UDP) |
| 21 | 1 | `uint8_t ipv6_hlim` | Layer 3 (IPv6) | Hop Limit |
| 22 | 16 | `uint64_t ipv6_src[2]` | Layer 3 (IPv6) | 128-bit Source IPv6 address |
| 38 | 16 | `uint64_t ipv6_dst[2]` | Layer 3 (IPv6) | 128-bit Destination IPv6 address |
| 54 | 2 | `uint16_t udp_src_port` | Layer 4 (UDP) | Source UDP port |
| 56 | 2 | `uint16_t udp_dst_port` | Layer 4 (UDP) | Destination UDP port |
| 58 | 2 | `uint16_t udp_length` | Layer 4 (UDP) | UDP header + payload length |
| 60 | 2 | `uint16_t udp_checksum` | Layer 4 (UDP) | UDP checksum |
| 62 | 2 | `uint8_t _padding[2]` | Padding | Explicit 2-byte math padding to 64 bytes |

- **Compile-Time Constraints:**
  - `static_assert(sizeof(raw_udp_ipv6_frame) == 64, "IPv6 UDP frame geometry must perfectly map to 64 bytes for L1 isolation.");`
  - `static_assert(offsetof(raw_udp_ipv6_frame, udp_src_port) == 54, "UDP header must start at exactly offset 54 in IPv6");`

## 3. Algorithms, Concurrency & Invariants
- **64-Byte Cache-Line Geometry:** The 62-byte wire header is padded by `_padding[2]` to 64 bytes and aligned with `alignas(64)` so standalone header instances or arrays of headers do not straddle cache-line boundaries.
- **No Extension Headers Assumption:** Assumes standard 40-byte IPv6 header (`ipv6_nxt == 17` directly preceding UDP at offset 54). Callers must handle network byte order for multi-byte fields.

## 4. Public API & Signatures
- `struct alignas(64) raw_udp_ipv6_frame` (trivially copyable, standard-layout, 64-byte aligned struct in `slabflux::net`; no member functions).
