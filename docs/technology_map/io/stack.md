# SlabFlux I/O: Network Stack ([`slabflux/io/stack.hpp`](../../../include/slabflux/io/stack.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Kernel-bypass data paths operate directly on raw Ethernet frames and bypass the OS network stack, so the host will not automatically answer L2/L3 control-plane probes such as ARP requests or ICMP Echo Requests unless user space handles them.
- **What It Is For & Where It Fits:** `slabflux::io::stack` is a stateless user-space infrastructure network responder (`handle_infrastructure_traffic`) that inspects raw Ethernet frames and synthesizes wire-ready ARP replies and ICMPv4 Echo Replies (with RFC 1071 checksums) directly into `tx_buffer` without kernel involvement. Use it in kernel-bypass ingress loops to keep the node reachable for ARP resolution and ICMP ping health checks.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Role in SlabFlux**: `stack` is a minimalist user-space infrastructure network responder designed to answer ARP requests and ICMPv4 Echo Requests directly from raw Ethernet frame buffers without OS kernel involvement.
- **Execution & Memory Model**: Stateless utility class operating directly on caller-provided `const void* frame` (input) and `void* tx_buffer` (output) pointers using unaligned/register-width integer loads/stores and `std::memcpy`.
- **Concurrency Model**: Completely stateless and reentrant (`noexcept`); concurrency safety depends solely on caller-owned `frame` and `tx_buffer` isolation.

## 2. Data Structures, Memory Layout & Alignment
`class stack` contains no member fields (stateless). Inside `handle_infrastructure_traffic`, it defines little-endian wire-format protocol constants:
- `ETH_TYPE_ARP = 0x0608` (EtherType `0x0806` in little-endian memory)
- `ETH_TYPE_IPV4 = 0x0008` (EtherType `0x0800` in little-endian memory)
- `ARP_OP_REQ = 0x0100` (ARP Request opcode `0x0001` in little-endian memory)
- `IP_PROTO_ICMP_V4 = 1`
- `ICMP_ECHO_REQUEST = 8`

## 3. Algorithms, Concurrency & Invariants
1. **EtherType Dispatch**: Reads `eth_type` at byte offset `12` of `frame`.
2. **ARP Handling (`eth_type == ETH_TYPE_ARP`)**:
   - Checks ARP opcode at offset `20`; if not `ARP_OP_REQ`, returns `true` without writing a reply.
   - Constructs an ARP reply in `tx_buffer`: sets Destination MAC to the request's Source MAC (`p + 6`), Source MAC to hardcoded `\xDE\xAD\xBE\xEF\xCA\xFE`, EtherType to `ETH_TYPE_ARP`, copies the 6-byte hardware/protocol type & length header (`p + 14`), sets ARP opcode at offset `20` to `0x0200` (ARP Reply `0x0002`), and swaps Sender/Target MAC and IPv4 addresses (`22..41`). Returns `true`.
3. **ICMPv4 Echo Handling (`eth_type == ETH_TYPE_IPV4` and `*(p + 23) == IP_PROTO_ICMP_V4`)**:
   - Computes `ip_hdr_len = (*(p + 14) & 0x0F) * 4` and locates `icmp_base = p + 14 + ip_hdr_len`.
   - Returns `false` if `*icmp_base != ICMP_ECHO_REQUEST`.
   - Swaps Ethernet MACs (`p + 6` and `p`), clones the 20-byte base IPv4 header (`p + 14`), and swaps IPv4 Source/Destination addresses at offsets `26` and `30`.
   - Reads `ip_len = __builtin_bswap16(*reinterpret_cast<const uint16_t*>(ip_base + 2))`; returns `false` if `ip_len < ip_hdr_len` (`SL_EXPECT_FALSE`).
   - Copies `icmp_len = ip_len - ip_hdr_len` bytes to `resp + 14 + ip_hdr_len`, sets ICMP type to `0` (Echo Reply), zeroes the 16-bit checksum field (`resp_icmp + 2`), and writes `calculate_checksum(resp_icmp, icmp_len)`. Returns `true`.
4. **RFC 1071 Checksum (`calculate_checksum`)**: Sums 16-bit words into a `uint64_t` accumulator, adds any trailing odd byte, folds carries (`(sum >> 16) + (sum & 0xFFFF)`), and returns the bitwise one's complement `static_cast<uint16_t>(~(sum + (sum >> 16)))`.

## 4. Public API & Signatures
- **Public Method**:
  ```cpp
  inline bool handle_infrastructure_traffic(const void* frame, void* tx_buffer) noexcept
  ```
  Returns `true` for ARP frames or valid ICMPv4 Echo Requests (populating `tx_buffer` for ARP requests and ICMP Echo Requests), and `false` for all other traffic or malformed lengths.
- **Private Helper**:
  ```cpp
  static inline uint16_t calculate_checksum(void* b, int len) noexcept
  ```

## 5. Internal Dependencies
- [`slabflux/io/header_parser.hpp`](../../../include/slabflux/io/header_parser.hpp)
