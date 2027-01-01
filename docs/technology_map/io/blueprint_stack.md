# Blueprint: stack.hpp

**Header:** [`include/slabflux/io/stack.hpp`](../../../include/slabflux/io/stack.hpp)

## 1. Architectural Role
Minimalist user-space L2/L3 infrastructure responder in `slabflux::io`. Provides inline, allocation-free packet crafting for ARP resolution and ICMPv4 Echo (ping) replies directly from an incoming Ethernet frame into a caller-supplied transmit buffer.

## 2. Core Components & API Quick-Reference
- **`class stack`**
  - **`inline bool handle_infrastructure_traffic(const void* frame, void* tx_buffer) noexcept`**
    - Reads the big-endian EtherType at byte offset `12` (`ETH_TYPE_ARP = 0x0608`, `ETH_TYPE_IPV4 = 0x0008` in little-endian load).
    - **ARP (`ETH_TYPE_ARP`):** If opcode at offset `20` is `ARP_OP_REQ` (`0x0100`), constructs an ARP reply (`0x0200`) in `tx_buffer` using local MAC `\xDE\xAD\xBE\xEF\xCA\xFE` and swapped sender/target MAC/IP fields. Returns `true` for all ARP frames.
    - **ICMPv4 (`ETH_TYPE_IPV4`):** Checks IPv4 protocol byte at offset `23` (`IP_PROTO_ICMP_V4 = 1`) and ICMP type at `ip_base + ip_hdr_len` (`ICMP_ECHO_REQUEST = 8`). Swaps Ethernet MACs and IPv4 src/dst addresses, validates `ip_len >= ip_hdr_len`, copies the ICMP payload, sets ICMP type to `0` (Echo Reply), and writes the RFC 1071 checksum. Returns `true` on valid Echo Request, `false` otherwise.
  - **`private static inline uint16_t calculate_checksum(void* b, int len) noexcept`**
    - Computes the 16-bit one's-complement RFC 1071 checksum with final carry fold.

## 3. Integration & Constraints
- **Endianness:** Assumes a little-endian host (`ETH_TYPE_ARP = 0x0608`, `ETH_TYPE_IPV4 = 0x0008`, `ARP_OP_REQ = 0x0100`, `__builtin_bswap16`).
- **Hardcoded Identity:** ARP replies advertise the fixed MAC address `DE:AD:BE:EF:CA:FE`.
- **Buffer Safety:** Caller must ensure `frame` contains a valid Ethernet/IP/ICMP frame and `tx_buffer` has sufficient capacity for the full response frame.
- **Dependencies:** [`include/slabflux/io/header_parser.hpp`](../../../include/slabflux/io/header_parser.hpp).
