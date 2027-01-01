# Blueprint: wire_protocol.hpp

**Header:** [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)

## 1. Architectural Role
`wire_protocol.hpp` defines the binary framing headers and fixed-MTU ingress/egress packet envelopes in `slabflux::transport`. These structs standardize the memory layout passed between `io_uring` ingress/egress rings and downstream stream defragmenters (`tcp_stream_defragmenter`).

## 2. Core Components & API Quick-Reference
All types reside in `namespace slabflux::transport`:
- **`struct wire_header`** (`#pragma pack(push, 2)`):
  - `uint16_t type_id` — Message type tag.
  - `uint32_t payload_len` — Exact byte length of the trailing payload.
- **`struct alignas(64) raw_tcp_frame`**:
  - `static constexpr uint16_t ID = 0x0A11`
  - `uint32_t connection_id`
  - `uint16_t payload_length`
  - `char data[1460]` — Sized to standard Ethernet MTU payload boundaries.
- **`struct egress_header`**:
  - `uint32_t connection_id`
  - `uint32_t frame_length`
  - `uint16_t type_id`
  - `uint16_t is_last` — `1` if this is the final slice of an L7 message.
- **`struct alignas(64) raw_egress_packet`**:
  - `static constexpr uint16_t ID = 0x0E64`
  - `egress_header header`
  - `char payload[1460]`

## 3. Integration & Constraints
- **Alignment & Packing:** `wire_header` is 2-byte packed (6 bytes total). `raw_tcp_frame` and `raw_egress_packet` are `alignas(64)` to prevent false sharing across cache lines.
- **Defragmenter Compatibility:** `raw_tcp_frame` exposes `.data`, `.payload_length`, and `.connection_id`, matching the primary `if constexpr` branch in `tcp_stream_defragmenter::on(InboundEnvelope&)`.
- **Related Files:**
  - Header: [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
  - Sibling & Foundation Docs: [`wire_protocol.md`](wire_protocol.md), [`foundation_wire_protocol.md`](foundation_wire_protocol.md), [`blueprint_tcp_stream_defragmenter.md`](blueprint_tcp_stream_defragmenter.md)
