# SlabFlux Net: Raw TCP IPv6 Frame ([`slabflux/net/raw_tcp_ipv6_frame.hpp`](../../../include/slabflux/net/raw_tcp_ipv6_frame.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard OS TCP/IP stacks parse Ethernet, IPv6, and TCP headers inside the kernel (`sk_buff`) and copy payloads across the user-kernel boundary. In a kernel-bypass stack, re-implementing header parsing with incremental byte-stream deserializers or unpacked C++ structs adds branching overhead, risks unaligned-offset bugs, and can split header metadata across L1 cache lines.
- **What It Is For & Where It Fits:** `raw_tcp_ipv6_frame` defines a stateless, packed 128-byte (two L1 cache lines) wire overlay for Ethernet II + IPv6 + TCP + options. Core user-space transport components—including `virtual_tcp_socket`, `tcp_gateway`, `tcp_flow_engine`, and `ip_spatial_defragmenter_ipv6`—reinterpret raw NIC DMA / `rte_pktmbuf` buffers directly as `raw_tcp_ipv6_frame` to read and construct IPv6/TCP headers in place, including stateless SYN-ACK and RST-ACK generation. Use it for zero-copy IPv6/TCP header inspection and emission on the kernel-bypass path.

## 1. Architectural Overview
**Namespace:** `slabflux::net`

`raw_tcp_ipv6_frame` defines a stateless, packed physical memory map for an Ethernet II + IPv6 + TCP segment, padded to 128 bytes (two 64-byte L1 cache lines) for direct NIC DMA / DPDK mbuf overlay and cache-line-isolated header processing.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) raw_tcp_ipv6_frame` (`#pragma pack(push, 1)`)

#### Layer 2: Ethernet II (14 Bytes, offsets `0..13`)
| Offset | Field | Type | Size | Description |
|---|---|---|---|---|
| `0` | `dest_mac` | `uint8_t[6]` | 6 | Destination MAC address. |
| `6` | `src_mac` | `uint8_t[6]` | 6 | Source MAC address. |
| `12` | `eth_type` | `uint16_t` | 2 | EtherType (`0x86DD` for IPv6). |

#### Layer 3: IPv6 (40 Bytes, offsets `14..53`)
| Offset | Field | Type | Size | Description |
|---|---|---|---|---|
| `14` | `ipv6_flow` | `uint32_t` | 4 | Version (4 bits), Traffic Class (8 bits), Flow Label (20 bits). |
| `18` | `ipv6_plen` | `uint16_t` | 2 | IPv6 payload length (excludes the 40-byte IPv6 header). |
| `20` | `ipv6_nxt` | `uint8_t` | 1 | Next Header (`6` for TCP). |
| `21` | `ipv6_hlim` | `uint8_t` | 1 | Hop Limit. |
| `22` | `ipv6_src` | `uint64_t[2]` | 16 | 128-bit source IPv6 address. |
| `38` | `ipv6_dst` | `uint64_t[2]` | 16 | 128-bit destination IPv6 address. |

#### Layer 4: TCP & Options (74 Bytes, offsets `54..127`)
| Offset | Field | Type | Size | Description |
|---|---|---|---|---|
| `54` | `tcp_src_port` | `uint16_t` | 2 | Source TCP port. |
| `56` | `tcp_dst_port` | `uint16_t` | 2 | Destination TCP port. |
| `58` | `tcp_seq` | `uint32_t` | 4 | TCP sequence number. |
| `62` | `tcp_ack` | `uint32_t` | 4 | TCP acknowledgement number. |
| `66` | `tcp_data_offset` | `uint8_t` | 1 | Data offset (upper 4 bits) and reserved bits. |
| `67` | `tcp_flags` | `uint8_t` | 1 | TCP control flags. |
| `68` | `tcp_window` | `uint16_t` | 2 | Receive window size. |
| `70` | `tcp_checksum` | `uint16_t` | 2 | TCP checksum. |
| `72` | `tcp_urgent_ptr` | `uint16_t` | 2 | Urgent pointer. |
| `74` | `tcp_options` | `uint8_t[54]` | 54 | TCP options / padding extending the 74-byte base headers to 128 bytes. |

### Compile-Time Invariants (`static_assert`)
- `sizeof(raw_tcp_ipv6_frame) == 128` — Ensures exact 2x 64-byte cache-line geometry for L1 isolation.
- `offsetof(raw_tcp_ipv6_frame, ipv6_flow) == 14` — Ensures the IPv6 header begins immediately after the 14-byte Ethernet header.
- `offsetof(raw_tcp_ipv6_frame, tcp_src_port) == 54` — Ensures the TCP header begins immediately after the 40-byte IPv6 header.

## 3. Algorithms, Concurrency & Invariants
This header defines a stateless wire-format struct with no methods or concurrency primitives. All multi-byte protocol fields are stored in wire (network) byte order.

## 4. Public API & Signatures
```cpp
namespace slabflux::net {
#pragma pack(push, 1)
    struct alignas(64) raw_tcp_ipv6_frame { /* ... */ };
#pragma pack(pop)
}
```

## 5. Internal Dependencies
None (only includes `<cstddef>` and `<cstdint>`).
