# SlabFlux Transport & Wire Protocols (`slabflux/transport/`)

## 1. Architectural Overview
TCP and framed byte streams arrive fragmented across MTU boundaries; reassembling them with `std::vector` or `std::string` buffers, byte-by-byte delimiter loops, and virtual parser states causes heap-allocation jitter, cache misses, and branch mispredictions on the hot path.

Within `slabflux::transport`, this Layer-4-to-Layer-7 framing and reassembly layer defines cache-aligned wire and egress envelopes (`wire_header`, `raw_tcp_frame`, `egress_header`, `raw_egress_packet`), pre-allocated per-connection `session_context` arenas, SIMD-accelerated delimiter scanning (`baremetal_parser`), and the `tcp_stream_defragmenter` stage. Sitting between raw socket/I/O ingress envelopes and upstream L7 protocol handlers, these primitives bridge raw ingress/egress buffers with deterministic Layer-7 parsing without heap allocations on the hot path.

## 2. Data Structures & Memory Layout

### Wire Framing Envelopes ([`wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp))
- **`struct wire_header`** (`#pragma pack(push, 2)`):
  - `uint16_t type_id` — Match tag footprint.
  - `uint32_t payload_len` — Exact byte length of the trailing payload.
- **`struct alignas(64) raw_tcp_frame`**:
  - `static constexpr uint16_t ID = 0x0A11;`
  - `uint32_t connection_id;`
  - `uint16_t payload_length;`
  - `char data[1460];` — Sized to fit standard Ethernet MTU payload boundaries.
- **`struct egress_header`**:
  - `uint32_t connection_id;`
  - `uint32_t frame_length;`
  - `uint16_t type_id;`
  - `uint16_t is_last;` (`1` if final slice of an L7 message).
- **`struct alignas(64) raw_egress_packet`**:
  - `static constexpr uint16_t ID = 0x0E64;`
  - `egress_header header;`
  - `char payload[1460];`

### Transport Session Window ([`session_context.hpp`](../../../include/slabflux/transport/session_context.hpp))
- **`template <typename ProtocolState, std::size_t BufferCapacity = 524288> struct alignas(64) session_context`**:
  - `char buffer[BufferCapacity];` — Pre-allocated streaming arena (default 512 KiB).
  - `std::size_t accumulated_bytes{0};`
  - `std::size_t read_offset{0};`
  - `alignas(64) ProtocolState protocol_state;` — Cache-line-aligned L7 parser state.

### Stream Defragmenter ([`tcp_stream_defragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_defragmenter.hpp))
- **`template <typename ProtocolParser, typename ProtocolState, typename NextHandler, typename InboundEnvelope> class tcp_stream_defragmenter`**:
  - `using event_types = std::tuple<InboundEnvelope>;`
  - `static inline thread_local std::array<session_context<ProtocolState, 524288>, 1024> local_registry_{};` — Thread-local fixed array of 1024 session contexts.

## 3. Algorithms & Invariants
- **Compile-Time State Reset (`session_context::clear()`):** Uses `if constexpr (requires(ProtocolState s) { s.reset(); })` to call `protocol_state.reset()` when available, falling back to `protocol_state = ProtocolState{}` while zeroing `accumulated_bytes` and `read_offset`.
- **SIMD Delimiter Scanning (`baremetal_parser::find_delimiter`):** Scans `len` bytes for `del` using AVX-512 (`_mm512_set1_epi8`), AVX2, or SSE2 intrinsics with `tzcnt_64` bitmask extraction.
- **Zero-Overhead Envelope Trait Dispatch (`tcp_stream_defragmenter::on`):** Uses `if constexpr (requires { frame.data; frame.payload_length; frame.connection_id; })` to extract payload pointers and connection IDs across heterogeneous envelope types at compile time.

## 4. Public API & Usage
- `slabflux::transport::wire_header`, `raw_tcp_frame`, `egress_header`, `raw_egress_packet` ([`wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp))
- `slabflux::transport::session_context<ProtocolState, BufferCapacity>` ([`session_context.hpp`](../../../include/slabflux/transport/session_context.hpp))
- `slabflux::transport::parser_status` (`OK`, `INCOMPLETE`, `ERROR`, `CHUNK_READY`) and `baremetal_parser` ([`baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp))
- `slabflux::transport::tcp_stream_defragmenter<ProtocolParser, ProtocolState, NextHandler, InboundEnvelope>` ([`tcp_stream_defragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_defragmenter.hpp))

### Usage Example
```cpp
#include "slabflux/transport/wire_protocol.hpp"
#include "slabflux/transport/session_context.hpp"

struct dummy_l7_state { void reset() noexcept {} };
slabflux::transport::session_context<dummy_l7_state> ctx{};
```

## 5. Headers & Related Docs
- **Headers:**
  - [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
  - [`include/slabflux/transport/session_context.hpp`](../../../include/slabflux/transport/session_context.hpp)
  - [`include/slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp)
  - [`include/slabflux/transport/tcp_stream_defragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_defragmenter.hpp)
  - [`include/slabflux/transport/egress_envelope.hpp`](../../../include/slabflux/transport/egress_envelope.hpp)
- **Related Docs:**
  - [Math Overview](./math.md)
  - [Net Transport Docs](../net/transport.md)
  - [Wire Protocol Docs](../net/wire_protocol.md)
