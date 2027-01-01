# SlabFlux Net: Invariant-Driven TCP Flow Engine ([`tcp_flow_engine.hpp`](../../../include/slabflux/net/tcp_flow_engine.hpp))

## 1. Architectural Overview
Traditional TCP/IP stacks (Linux, BSD, lwIP) manage the TCP lifecycle (LISTEN, SYN_SENT, ESTABLISHED, TIME_WAIT, etc.) using massive, deeply nested `switch/case` state machines and assemble packets from dynamically allocated `sk_buff` or `mbuf` chains. On ultra-low-latency paths, these unpredictable branches thrash the CPU's branch target buffer and degrade instruction cache locality, while dynamic packet assembly introduces heap fragmentation and scalar checksum overhead.

The `tcp_flow_engine` completely abandons the textbook state-diagram approach. It implements SlabFlux's **$O(1)$ branchless bitmask state machine** (`phase_mask` on `tcp_transmission_control_block`), cache-line-aligned `outbound_tcp_segment` header/payload fusion, unsigned-underflow sequence validation, and SIMD-friendly checksum synthesis (`tcp_wire_engine`), maintaining 100% RFC-compliant on-the-wire behavior without the traditional software overhead. Sitting directly beneath `tcp_gateway` (which calls `tcp_flow_engine::process_inbound()`), it coordinates with `tcp_transmission_control_block`, `tcp_spatial_ooo_matrix`, and `tcp_syn_cookie`.

## 2. Bitmask-Driven State Transitions
TCP states are mapped directly to binary flags within a `phase_mask` on the `tcp_transmission_control_block` (TCB).

```cpp
enum tcp_phase_bits : uint8_t {
    PHASE_CLOSED      = 0x00,
    PHASE_LISTEN      = 0x01,
    PHASE_SYN_SENT    = 0x02,
    PHASE_ESTABLISHED = 0x08,
    // ...
};
```
State transitions are executed via bitwise `OR`/`AND` operations instead of branching. For example, receiving an ACK during the `SYN_RCVD` phase deterministically promotes the mask to `PHASE_ESTABLISHED` using a simple bitwise assignment, eliminating the need for `if (state == SYN_RCVD) { ... }` blocks in the hot path.

## 3. Structural Encapsulation & Alignment
In standard stacks, packets are built dynamically by allocating `sk_buff` or `mbuf` structures and appending headers via linked lists. This causes memory fragmentation and cache misses.

SlabFlux dictates a strict **Structural Fusion** geometry:
```cpp
template <size_t MSS = 1460>
struct alignas(64) outbound_tcp_segment {
    raw_tcp_ipv4_frame header; // Exactly 64 bytes (L1 Cache Line)
    char payload[MSS];         // Contiguous payload block
};
```
By packing the L2/L3/L4 headers into exactly 64 bytes (one cache line), the system guarantees that synthesizing outbound headers requires exactly one L1 cache transaction. The payload immediately follows, allowing NIC DMA engines to read the entire segment linearly.

## 4. Branchless AVX Checksum Synthesis
The `tcp_wire_engine` performs 1's complement TCP/IP checksum validation and generation. 
Instead of scalar loops, it utilizes auto-vectorizable 32-bit/64-bit block additions that the compiler lowers to SIMD instructions. The 64-bit accumulator is then folded into a 16-bit word branchlessly using shift-and-add arithmetic.

## 5. Security & Invariants
- **Sequence Bounding:** Ingress sequence validation (`seq - rcv_nxt <= rcv_wnd`) relies on unsigned integer underflow. Any packet outside the valid window underflows to a massive number and is instantly rejected in a single CPU cycle.
- **Zero Dynamic Allocation:** The TCB strictly points to pre-allocated, wait-free memory rings (`tx_unacked_ring`, `rx_stream_ring`). State tracking itself requires zero heap activity.

## API & Symbols Reference
- `enum tcp_flags`
- `get_header()`
- `rte_pktmbuf_mtod()`
- `get_payload()`
- `rte_pktmbuf_mtod_offset()`
- `get_payload_length()`
- `set_payload_length()`
- `retain()`
- `release()`
- `trigger_challenge_ack()`
- `process_inbound()`
- `prepare_outbound_header()`
- `constexpr()`
- `prepare_outbound()`
- `dispatch_control_frames()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)
- [`slabflux/net/tcp_transmission_control_block.hpp`](../../../include/slabflux/net/tcp_transmission_control_block.hpp)
- [`slabflux/net/tcp_spatial_ooo_matrix.hpp`](../../../include/slabflux/net/tcp_spatial_ooo_matrix.hpp)
- [`slabflux/net/raw_tcp_ipv4_frame.hpp`](../../../include/slabflux/net/raw_tcp_ipv4_frame.hpp)
- [`slabflux/net/raw_tcp_ipv6_frame.hpp`](../../../include/slabflux/net/raw_tcp_ipv6_frame.hpp)
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
- [`slabflux/net/tcp_wire_engine.hpp`](../../../include/slabflux/net/tcp_wire_engine.hpp)
- [`slabflux/net/tcp_syn_cookie.hpp`](../../../include/slabflux/net/tcp_syn_cookie.hpp)
