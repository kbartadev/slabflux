# SlabFlux Net: Raw ARP Frame ([`slabflux/net/raw_arp_frame.hpp`](../../../include/slabflux/net/raw_arp_frame.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** When bypassing the OS kernel network stack, user-space packet engines cannot rely on the kernel to answer Address Resolution Protocol (ARP) requests or construct Ethernet headers. Parsing or serializing ARP packets by hand with byte-offset arithmetic (`buf + 14`, `buf + 28`) is error-prone, while unpacked C++ structs introduce compiler alignment padding that mismatches wire offsets and causes cache-line straddling across consecutive frame slots.
- **What It Is For & Where It Fits:** `raw_arp_frame` provides a packed, 64-byte cache-line-aligned overlay for an Ethernet II + IPv4 ARP packet (`42` wire bytes plus `22` bytes of trailing padding). Upstream DPDK / raw NIC RX and TX handlers cast `rte_pktmbuf` data pointers directly to `raw_arp_frame*` to inspect inbound ARP requests or synthesize ARP replies in place without copying or heap allocation. Use it whenever user-space L2/L3 code needs zero-copy ARP frame parsing or construction.

## 1. Architectural Overview
**Namespace:** `slabflux::net`

`raw_arp_frame` defines a hardware-aligned, packed physical memory layout for a Layer 2 Ethernet + Address Resolution Protocol (ARP) frame for IPv4 over Ethernet. It tiles the 14-byte Ethernet II header and 28-byte ARP payload with 22 bytes of trailing padding to exactly one 64-byte L1 cache line.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) raw_arp_frame` (`#pragma pack(push, 1)`)
| Offset | Field | Type | Size (Bytes) | Description |
|---|---|---|---|---|
| `0` | `dest_mac` | `uint8_t[6]` | 6 | Destination Ethernet MAC address. |
| `6` | `src_mac` | `uint8_t[6]` | 6 | Source Ethernet MAC address. |
| `12` | `eth_type` | `uint16_t` | 2 | EtherType (`0x0806` for ARP, network byte order). |
| `14` | `hw_type` | `uint16_t` | 2 | Hardware type (`0x0001` for Ethernet). |
| `16` | `proto_type` | `uint16_t` | 2 | Protocol type (`0x0800` for IPv4). |
| `18` | `hw_len` | `uint8_t` | 1 | Hardware address length (`6`). |
| `19` | `proto_len` | `uint8_t` | 1 | Protocol address length (`4`). |
| `20` | `opcode` | `uint16_t` | 2 | ARP operation (`1` = Request, `2` = Reply). |
| `22` | `sender_mac` | `uint8_t[6]` | 6 | Sender hardware MAC address. |
| `28` | `sender_ip` | `uint32_t` | 4 | Sender IPv4 protocol address. |
| `32` | `target_mac` | `uint8_t[6]` | 6 | Target hardware MAC address. |
| `38` | `target_ip` | `uint32_t` | 4 | Target IPv4 protocol address. |
| `42` | `reserved_padding` | `uint8_t[22]` | 22 | Trailing padding tiling the struct to 64 bytes. |

- **Total Size & Alignment:** `alignas(64)` with `#pragma pack(push, 1)` produces a 64-byte structure (`14 + 28 + 22 = 64` bytes).

## 3. Algorithms, Concurrency & Invariants
This header defines a passive wire-format struct with no methods, state machines, or concurrency primitives. Multi-byte fields (`eth_type`, `hw_type`, `proto_type`, `opcode`, `sender_ip`, `target_ip`) represent raw wire bytes in network byte order.

## 4. Public API & Signatures
```cpp
namespace slabflux::net {
#pragma pack(push, 1)
    struct alignas(64) raw_arp_frame { /* ... */ };
#pragma pack(pop)
}
```

## 5. Internal Dependencies
None (only includes `<cstdint>`).
