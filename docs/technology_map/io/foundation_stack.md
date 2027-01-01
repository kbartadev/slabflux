# Foundation: stack.hpp

**Header:** [`include/slabflux/io/stack.hpp`](../../../include/slabflux/io/stack.hpp)

## 1. Theoretical & Hardware Foundation

When an application takes direct ownership of a NIC queue via kernel bypass (e.g., AF_XDP or DPDK), the host OS network stack no longer sees incoming frames on that queue. Minimal L2/L3 infrastructure responders—specifically ARP (Address Resolution Protocol) and ICMPv4 Echo (ping)—must therefore be handled in user space so switches, routers, and health-check probes can resolve MAC addresses and verify reachability without kernel intervention.

To keep the response path deterministic and free of dynamic allocations, frames are inspected at fixed wire offsets and reconstructed directly into a caller-supplied `tx_buffer`. Protocol headers are inverted in place by swapping source and destination MAC/IP fields, and the ICMPv4 checksum is recomputed using the standard RFC 1071 16-bit one's-complement sum accumulated in a 64-bit register before folding carries.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/stack.hpp`](../../../include/slabflux/io/stack.hpp)
- **Namespace:** `slabflux::io`
- **Primary Symbol:** `class stack`
- **Key Invariants & Implementation Details:**
  - **`handle_infrastructure_traffic(const void* frame, void* tx_buffer) noexcept`:**
    - Inspects the Ethernet EtherType at byte offset 12 using little-endian constants (`ETH_TYPE_ARP = 0x0608`, `ETH_TYPE_IPV4 = 0x0008`).
    - **ARP Handling:** Checks for `ARP_OP_REQ = 0x0100` at offset 20 (returning `true` for non-requests). Builds an ARP reply (`0x0200`) in `tx_buffer` using local MAC `\xDE\xAD\xBE\xEF\xCA\xFE` and swapping sender/target MAC and IP fields.
    - **ICMPv4 Echo Handling:** Matches `IP_PROTO_ICMP_V4 = 1` at offset 23, derives `ip_hdr_len` from the IPv4 IHL nibble (`(*(p + 14) & 0x0F) * 4`), verifies `ICMP_ECHO_REQUEST = 8`, swaps Ethernet MACs and IPv4 source/destination addresses, validates `ip_len >= ip_hdr_len` via `__builtin_bswap16`, sets ICMP type to `0` (Echo Reply), and writes the checksum computed by `calculate_checksum`.
  - **`calculate_checksum(void* b, int len) noexcept`:** Accumulates 16-bit words into a `uint64_t` sum (handling any trailing odd byte), folds carries into 16 bits, and returns the bitwise one's complement.

## 3. References

1. **Kleen, A.** (2007). *A NUMA API for Linux*. (NUMA topology and thread pinning strategies for maximum network throughput).
