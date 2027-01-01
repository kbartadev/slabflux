# SlabFlux Net: Wire Protocol ([`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp))

## 1. Architectural Overview
Namespace: `slabflux::transport`

General-purpose network stacks and variable-layout serialization formats incur heap allocations, intermediate buffer copies, and unaligned memory accesses when moving packets between kernel/NIC rings and user-space handlers. Unconstrained payload sizes can also exceed standard Ethernet MTU boundaries and trigger IP fragmentation, while unaligned frame structs cause false sharing across producer and consumer cores.

`wire_protocol` defines the canonical fixed-layout binary framing structures (`wire_header`, `raw_tcp_frame`, `egress_header`, and `raw_egress_packet`) for ingress and egress network transport in SlabFlux. By mapping these structs directly onto pinned DMA/SHM memory pools and `io_uring` buffers, `wire_protocol` eliminates intermediate serialization and guarantees deterministic, bit-identical wire layouts, with both `raw_tcp_frame` (ingress) and `raw_egress_packet` (egress) 64-byte aligned and sized to 1460-byte payloads to fit standard 1500-byte Ethernet MTU frames.

## 2. Data Structures, Memory Layout & Alignment
- `struct wire_header` (packed with `#pragma pack(push, 2)`):
  - `uint16_t type_id` — Message type tag.
  - `uint32_t payload_len` — Exact byte length of the trailing payload.
- `struct alignas(64) raw_tcp_frame`:
  - `static constexpr uint16_t ID = 0x0A11` — Ingress frame identifier.
  - `uint32_t connection_id` — Associated TCP connection slot ID.
  - `uint16_t payload_length` — Valid byte count in `data`.
  - `char data[1460]` — Payload buffer sized to standard Ethernet MTU payload boundaries.
- `struct egress_header`:
  - `uint32_t connection_id` — Target TCP connection slot ID.
  - `uint32_t frame_length` — Byte length of the outbound frame slice.
  - `uint16_t type_id` — Message type tag.
  - `uint16_t is_last` — End-of-message flag (`1` if final slice of an L7 message).
- `struct alignas(64) raw_egress_packet`:
  - `static constexpr uint16_t ID = 0x0E64` — Outbound envelope identifier.
  - `egress_header header` — Stream slice metadata.
  - `char payload[1460]` — Outbound payload buffer.

## 3. Algorithms, Concurrency & Invariants
- **Cache-Line Isolation**: Both `raw_tcp_frame` and `raw_egress_packet` are `alignas(64)` so ingress (`io_uring`) and egress rings can transfer frames without false sharing across producer/consumer cores.
- **MTU Alignment**: Payloads are fixed at `1460` bytes to fit standard 1500-byte Ethernet MTU frames without IP fragmentation.
- **Packed Framing**: `wire_header` uses 2-byte packing (`#pragma pack(push, 2)`) to maintain a compact 6-byte wire prefix.

## 4. Public API & Signatures
```cpp
namespace slabflux::transport {
    #pragma pack(push, 2)
    struct wire_header {
        uint16_t type_id;
        uint32_t payload_len;
    };
    #pragma pack(pop)

    struct alignas(64) raw_tcp_frame {
        static constexpr uint16_t ID = 0x0A11;
        uint32_t connection_id;
        uint16_t payload_length;
        char data[1460];
    };

    struct egress_header {
        uint32_t connection_id;
        uint32_t frame_length;
        uint16_t type_id;
        uint16_t is_last;
    };

    struct alignas(64) raw_egress_packet {
        static constexpr uint16_t ID = 0x0E64;
        egress_header header;
        char payload[1460];
    };
}
```
