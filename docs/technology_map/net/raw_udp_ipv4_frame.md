# SlabFlux Net: Raw UDP IPv4 Frame ([`slabflux/net/raw_udp_ipv4_frame.hpp`](../../../include/slabflux/net/raw_udp_ipv4_frame.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Kernel-managed UDP sockets incur syscall and `sk_buff` copy overhead on every datagram, while naive user-space packet parsers that unpack Ethernet, IPv4, and UDP headers field-by-field into temporary structs waste CPU cycles and risk offset mismatches from compiler padding.
- **What It Is For & Where It Fits:** `raw_udp_ipv4_frame` provides a byte-packed, 42-byte wire-format overlay for Ethernet II + IPv4 (no options) + UDP headers. Components such as `tcp_gateway` and DPDK RX/TX datagram handlers cast raw DMA / `rte_pktmbuf` buffers directly to `raw_udp_ipv4_frame*` for zero-copy header inspection and in-place packet construction. Use it on IPv4 UDP kernel-bypass paths where exact 42-byte wire geometry is required.

## 1. Architectural Overview
- **Namespace:** `slabflux::net`
- **Role in SlabFlux:** Provides a stateless, flat, byte-packed physical memory overlay for a standard Ethernet II / IPv4 / UDP packet header. It enables zero-copy header parsing and construction directly over raw NIC DMA buffers or `rte_mbuf` / `io_uring` frame pointers without intermediate deserialization or heap allocations.
- **Execution & Concurrency Model:** Pure POD layout type; stateless and thread-safe when read from immutable packet buffers or written to thread-local TX buffers.

## 2. Data Structures, Memory Layout & Alignment
### `struct raw_udp_ipv4_frame`
Packed under `#pragma pack(push, 1)` to eliminate compiler-inserted struct padding and match wire-format byte offsets exactly (42 bytes total: 14-byte Ethernet II + 20-byte IPv4 + 8-byte UDP):

| Offset | Size | Field | Layer | Description |
| :--- | :--- | :--- | :--- | :--- |
| 0 | 6 | `uint8_t dest_mac[6]` | Layer 2 (Ethernet) | Destination MAC address |
| 6 | 6 | `uint8_t src_mac[6]` | Layer 2 (Ethernet) | Source MAC address |
| 12 | 2 | `uint16_t eth_type` | Layer 2 (Ethernet) | EtherType (e.g., `0x0800` in network byte order) |
| 14 | 1 | `uint8_t ip_ihl_ver` | Layer 3 (IPv4) | Version (4 bits) and Internet Header Length (4 bits) |
| 15 | 1 | `uint8_t ip_tos` | Layer 3 (IPv4) | Type of Service / DSCP + ECN |
| 16 | 2 | `uint16_t ip_len` | Layer 3 (IPv4) | Total IPv4 packet length |
| 18 | 2 | `uint16_t ip_id` | Layer 3 (IPv4) | Identification field |
| 20 | 2 | `uint16_t ip_frag_offset` | Layer 3 (IPv4) | Flags and fragment offset |
| 22 | 1 | `uint8_t ip_ttl` | Layer 3 (IPv4) | Time to Live |
| 23 | 1 | `uint8_t ip_protocol` | Layer 3 (IPv4) | Protocol number (`17` for UDP) |
| 24 | 2 | `uint16_t ip_checksum` | Layer 3 (IPv4) | IPv4 header checksum |
| 26 | 4 | `uint32_t ip_src` | Layer 3 (IPv4) | Source IPv4 address |
| 30 | 4 | `uint32_t ip_dst` | Layer 3 (IPv4) | Destination IPv4 address |
| 34 | 2 | `uint16_t udp_src_port` | Layer 4 (UDP) | Source UDP port |
| 36 | 2 | `uint16_t udp_dst_port` | Layer 4 (UDP) | Destination UDP port |
| 38 | 2 | `uint16_t udp_length` | Layer 4 (UDP) | UDP header + payload length |
| 40 | 2 | `uint16_t udp_checksum` | Layer 4 (UDP) | UDP checksum |

- **Compile-Time Constraints:**
  - `static_assert(sizeof(raw_udp_ipv4_frame) == 42, "raw_udp_ipv4_frame must be exactly 42 bytes");`

## 3. Algorithms, Concurrency & Invariants
- **Wire-Format Overlay:** Multi-byte integer fields (`eth_type`, `ip_len`, `ip_id`, `ip_frag_offset`, `ip_checksum`, `ip_src`, `ip_dst`, `udp_src_port`, `udp_dst_port`, `udp_length`, `udp_checksum`) map directly to network byte order (big-endian) on the wire. Callers are responsible for byte-order conversion.
- **No Options Assumption:** The 20-byte IPv4 header layout assumes `IHL == 5` (no IPv4 options).

## 4. Public API & Signatures
- `struct raw_udp_ipv4_frame` (trivially copyable, standard-layout, packed 42-byte header struct in `slabflux::net`; no member functions).

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
