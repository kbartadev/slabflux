# SlabFlux Net: TCP Routing Gateway ([`tcp_gateway.hpp`](../../../include/slabflux/net/tcp_gateway.hpp))

## 1. Architectural Overview
Conventional kernel demultiplexing maps 4-tuples to sockets using red-black trees or chained hash tables, incurring pointer-chasing cache misses on every arriving packet, while a lack of edge filtering lets malformed or undersized frames waste cycles deeper in the L4/L7 pipeline. The `tcp_gateway` eliminates both bottlenecks as the deterministic L2/L3-to-L4 demultiplexer (demux) bridging raw hardware frame acquisition (`matrix_nexus` or AF_XDP queues) to the internal L4 Virtual Sockets and `tcp_stream_defragmenter`.

Evaluating physical network frames before they reach application memory, `tcp_gateway` rejects undersized frames at the edge, resolves the `tcp_transmission_control_block` in $O(1)$ via `tcbs_[conn_id & 1023]`, and delegates L4 validation to `tcp_flow_engine::process_inbound()`. Once accepted, it slices off the L2/L3/L4 headers and injects the payload as an `inbound_frame` into `tcp_stream_defragmenter` for downstream Layer 7 parsing (`baremetal_parser` / `http_avx_parser`).

## 2. Spatial Hash Demultiplexing
When a packet arrives from the wire, the gateway must associate it with the correct `tcp_transmission_control_block` (TCB). Traditional kernels use complex red-black trees or chained hash tables to look up sockets by their 4-tuple (SrcIP, SrcPort, DstIP, DstPort).

SlabFlux mandates an $O(1)$ constraint:
```cpp
tcp_transmission_control_block& tcb = tcbs_[conn_id & 1023];
```
The gateway uses a statically allocated array of TCBs and resolves the connection via a branchless bitmask spatial hash (`& 1023`). This entirely prevents cache misses associated with pointer-chasing during socket lookups.

## 3. The Injection Triad
The Gateway performs a highly orchestrated 3-step maneuver upon receiving a raw `raw_tcp_ipv4_frame`:

1.  **L4 Engine Evaluation:** The raw frame is passed to `tcp_flow_engine::process_inbound()`. This branchlessly validates the sequence bounds, updates the acknowledgment cursors, and processes protocol flags (SYN/FIN).
2.  **Payload Slicing:** If the flow engine returns `true` (packet accepted), the gateway mathematically slices the L2/L3/L4 header block off the front of the frame.
3.  **Defragmenter Injection:** The remaining payload (if any) is wrapped in an ephemeral `inbound_frame` struct and injected directly into the existing `tcp_stream_defragmenter`.

## 4. Synergy with Existing Architecture
Because the `tcp_gateway` natively formats the accepted payload into an `inbound_frame` and calls `defragmenter_.on()`, it perfectly integrates with the existing SlabFlux Layer 7 parsing stack. 

The `tcp_stream_defragmenter` reorders any out-of-sequence packets natively and streams the contiguous data into the `baremetal_parser` or `http_avx_parser`, completely decoupling the application logic from the chaos of raw TCP/IP packet transmission.

## 5. Security Invariants
The `on_raw_frame` hot-path is guarded by an immediate `length < sizeof(raw_tcp_ipv4_frame)` check. Malformed, undersized packets from port-scanners or DoS tools are discarded at the extreme physical edge of the framework before they can consume CPU cycles in the Flow Engine or Defragmenter.

## API & Symbols Reference
- `struct mbuf_cleanup_guard`
- `struct inbound_stream_frame`
- `struct inbound_udp_frame`
- `struct inbound_udp_ipv6_frame`
- `bind_conduits()`
- `bind_mempool()`
- `get_tcb()`
- `stateless_syn_ack()`
- `stateless_syn_ack_ipv6()`
- `stateless_rst_ack()`
- `stateless_rst_ack_ipv6()`
- `send_udp()`
- `poll_temporal()`
- `on_raw_frame_ipv6()`

## Internal Dependencies
- [`slabflux/net/tcp_flow_engine.hpp`](../../../include/slabflux/net/tcp_flow_engine.hpp)
- [`slabflux/net/virtual_tcp_socket.hpp`](../../../include/slabflux/net/virtual_tcp_socket.hpp)
- [`slabflux/net/raw_tcp_ipv4_frame.hpp`](../../../include/slabflux/net/raw_tcp_ipv4_frame.hpp)
- [`slabflux/net/raw_udp_ipv6_frame.hpp`](../../../include/slabflux/net/raw_udp_ipv6_frame.hpp)
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
- [`slabflux/net/tcp_spatial_ooo_matrix.hpp`](../../../include/slabflux/net/tcp_spatial_ooo_matrix.hpp)
- [`slabflux/net/tcp_temporal_wheel.hpp`](../../../include/slabflux/net/tcp_temporal_wheel.hpp)
- [`slabflux/net/tcp_syn_cookie.hpp`](../../../include/slabflux/net/tcp_syn_cookie.hpp)
- [`slabflux/net/tcp_wire_engine.hpp`](../../../include/slabflux/net/tcp_wire_engine.hpp)
- [`slabflux/core/mpsc_pool.hpp`](../../../include/slabflux/core/mpsc_pool.hpp)
- [`slabflux/net/raw_udp_ipv4_frame.hpp`](../../../include/slabflux/net/raw_udp_ipv4_frame.hpp)
