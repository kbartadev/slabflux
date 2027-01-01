# SlabFlux Net: Transport

> **Header status:** No single `slabflux/net/transport.hpp` umbrella header exists in `include/`. Concrete transport primitives are implemented under [`include/slabflux/transport/`](../../../include/slabflux/transport/) with cross-domain ingress wiring in [`include/slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp).

## 1. Architectural Overview
Kernel-bypass NIC rings (`DPDK`, `AF_XDP`) and `io_uring` deliver arbitrary-length L4/L5 byte slices that do not align with Layer 7 message boundaries. Naive stream reassembly relies on per-connection heap buffers, dynamic allocations during fragmentation, and scalar delimiter scanning, causing allocator contention, false sharing, and parsing bottlenecks.

The SlabFlux transport layer addresses this by serving as the L4/L5-to-L7 framing, reassembly, segmentation, and SIMD parsing layer across kernel-bypass (`DPDK`, `AF_XDP`) and `io_uring` ingress/egress paths. Upstream I/O runtimes feed inbound frames into `tcp_stream_session` and `tcp_stream_defragmenter` backed by cache-line-isolated `session_context` storage, while downstream business handlers use `tcp_stream_fragmenter` to slice outbound payloads into 1460-byte `raw_egress_packet` frames and `baremetal_parser` or `http2_frame_parser` for SIMD-accelerated L7 header parsing, with cross-domain ingress/compute wiring via `bimodal_shield_wiring`. By decoupling L4/L5 byte-stream boundaries from L7 protocol state machines, network I/O runtimes and business handlers communicate exclusively through fixed-capacity, statically aligned buffers and lock-free conduits.

## 2. Data Structures & Memory Layout
- **Wire Framing (`wire_protocol.hpp`)**:
  - `wire_header` (`#pragma pack(push, 2)`): `uint16_t type_id`, `uint32_t payload_len`.
  - `raw_tcp_frame` (`alignas(64)`, `ID = 0x0A11`): `uint32_t connection_id`, `uint16_t payload_length`, `char data[1460]` (sized to Ethernet MTU payload boundaries).
  - `egress_header`: `uint32_t connection_id`, `uint32_t frame_length`, `uint16_t type_id`, `uint16_t is_last` (`1` for the final slice of an L7 message).
  - `raw_egress_packet` (`alignas(64)`, `ID = 0x0E64`): `egress_header header`, `char payload[1460]`.
- **Session State (`session_context.hpp`)**:
  - `session_context<ProtocolState, BufferCapacity = 524288>` (`alignas(64)`): holds `char buffer[BufferCapacity]`, `std::size_t accumulated_bytes`, `std::size_t read_offset`, and an `alignas(64) ProtocolState protocol_state`.
- **HTTP/1.x & HTTP/2 Framing (`http_frame.hpp`, `http2_frame_parser.hpp`)**:
  - `http_header` (`alignas(16)`): `std::string_view key`, `std::string_view value`.
  - `http_frame` (`alignas(64)`): `method`, `uri`, `version`, `std::array<http_header, 32> headers`, `header_count`, `body`, `is_chunked`, `has_content_length`, `content_length`, `accumulated_body_size`, `total_bytes_consumed`, `parser_state internal_state`, and `consumed_in_state`. Enforces `MAX_BODY_SIZE` (16 MiB), `MAX_HEADERS` (32), `MAX_METHOD_SIZE` (16), `MAX_URI_SIZE` (2048), and `MAX_HEADER_FIELD_SIZE` (4096).
  - `http2_frame_header`: `uint32_t length` (24-bit), `http2_frame_type type`, `uint8_t flags`, `uint32_t stream_id` (31-bit).

## 3. Algorithms & Invariants
- **Cache-Line Isolation**: `raw_tcp_frame`, `raw_egress_packet`, `session_context`, `session_storage_registry`, and `http_frame` enforce `alignas(64)` to prevent false sharing across adjacent pool slots or thread-local contexts.
- **Stream Defragmentation & Matrix Realignment (`tcp_stream_session.hpp`, `tcp_stream_defragmenter.hpp`, `egress_envelope.hpp`)**:
  - Incoming frames are extracted via compile-time trait detection (`frame.data`/`frame.payload_length`, `frame.payload()`/`frame.size()`, or `frame.ptr()`/`frame.length()`).
  - When `read_offset + accumulated_bytes + incoming_length > BufferCapacity`, unread bytes are shifted to index `0` via `std::memmove`, and `protocol_state` is reset so `std::string_view` slices never dangle.
  - `tcp_stream_session::process_stream` additionally enforces a zombie-fragment guard: if an incomplete frame exceeds 40% of `BufferCapacity` (`BufferCapacity * 2 / 5`), `ctx.clear()` resets the session.
  - `session_storage_registry<ProtocolState, MaxConnections = 1024>` allocates contexts on the heap via `posix_memalign(..., 64, ...)` and placement `new` to avoid TLS stack overflow, indexing by `connection_id % MaxConnections`.
- **Outbound Fragmentation (`tcp_stream_fragmenter.hpp`)**:
  - `tcp_stream_fragmenter::fragment_and_push` slices `std::string_view` payloads into at most 1460-byte `raw_egress_packet` frames, packs tagged pointers via `core::tagged_pointer::pack(raw_egress_packet::ID, packet)`, and flushes in batches of up to 16 tokens using `push_batch` (when supported) or `try_push` with `_mm_pause()` backpressure.
- **SIMD Parsing (`baremetal_parser.hpp`, `http2_frame_parser.hpp`)**:
  - `baremetal_parser::find_delimiter` accelerates delimiter scanning with AVX-512 (`_mm512_cmpeq_epi8_mask`), AVX2 (`_mm256_movemask_epi8`), or SSE2 (`_mm_movemask_epi8`) with scalar fallback.
  - `http2_frame_parser::parse_header` decodes the 9-octet big-endian HTTP/2 frame header in `O(1)` time.
- **Cross-Domain Shield Wiring (`bimodal_shield_wiring.hpp`)**:
  - `bimodal_shield_wiring<ConduitType, T, Allocator>` connects `sovereign_signal<T>::validate_and_vaporize()` on the I/O ingress thread with `autologous_isomorphism` on the compute thread across cache-line-isolated state.

## 4. Public API & Usage
- `slabflux::transport::tcp_stream_session<ProtocolParser, ProtocolState, BusinessHandler, InboundEnvelope, BufferCapacity>::process_stream(ctx, frame)`: Incremental L4/L5 reassembly and L7 dispatch.
- `slabflux::transport::tcp_stream_defragmenter<ProtocolParser, ProtocolState, NextHandler, InboundEnvelope>::on(frame)`: Demuxer-compatible entry point (`using event_types = std::tuple<InboundEnvelope>`).
- `slabflux::transport::tcp_stream_fragmenter<ConduitType, PoolType>::fragment_and_push(connection_id, type_id, large_payload)`: Zero-allocation outbound segmentation.
- `slabflux::transport::http2_frame_parser::parse_header(buffer, out_header)`: Parses a 9-byte HTTP/2 frame header into `http2_frame_header`.
- `slabflux::transport::baremetal_parser::find_delimiter(ptr, len, del)`: SIMD delimiter scan returning byte offset or `std::string_view::npos`.

## 5. Linked Headers & Related Docs
- Headers:
  - [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
  - [`slabflux/transport/session_context.hpp`](../../../include/slabflux/transport/session_context.hpp)
  - [`slabflux/transport/tcp_stream_session.hpp`](../../../include/slabflux/transport/tcp_stream_session.hpp)
  - [`slabflux/transport/tcp_stream_defragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_defragmenter.hpp)
  - [`slabflux/transport/tcp_stream_fragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_fragmenter.hpp)
  - [`slabflux/transport/egress_envelope.hpp`](../../../include/slabflux/transport/egress_envelope.hpp)
  - [`slabflux/transport/http_frame.hpp`](../../../include/slabflux/transport/http_frame.hpp)
  - [`slabflux/transport/http2_frame_parser.hpp`](../../../include/slabflux/transport/http2_frame_parser.hpp)
  - [`slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp)
  - [`slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp)
- Related Docs:
  - [Transport Index](../transport/transport.index.md)
  - [Net Index](net.index.md)
  - [Bimodal Shield Wiring](bimodal_shield_wiring.md)
