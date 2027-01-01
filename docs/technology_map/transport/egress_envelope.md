# SlabFlux Transport: Egress Envelope ([`slabflux/transport/egress_envelope.hpp`](../../../include/slabflux/transport/egress_envelope.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Raw network transports (`io_uring`, sockets, DPDK mbufs, `AF_XDP`) deliver arbitrary byte bursts that split or coalesce application protocol messages, and coupling stream reassembly to a single I/O backend or using shared synchronized maps introduces lock contention and runtime polymorphism overhead on the ingress path.
- **What It Is For & Where It Fits:** `slabflux::transport::tcp_stream_defragmenter` (defined in `egress_envelope.hpp`) is a `core::demuxer`-compatible L4/L5 stream reassembly stage that uses compile-time trait extraction (`if constexpr (requires { ... })`), a `thread_local` 1024-slot `session_context` ring, and a `ProtocolParser` (such as `baremetal_parser`) to reassemble fragmented packets into complete `ProtocolState` frames before dispatching them to `NextHandler`.

## 1. Architectural Overview
- **Namespace**: `slabflux::transport`
- **Role in SlabFlux**: Stateless L4/L5 stream boundary defragmentation engine (`tcp_stream_defragmenter`) that reassembles fragmented inbound network bursts into complete application-layer protocol frames before dispatching them downstream.
- **Execution & Memory Model**: Fully integrates with `core::demuxer` fold expressions via `using event_types = std::tuple<InboundEnvelope>;` and `on(InboundEnvelope&) noexcept`. Agnostic to underlying network I/O runtimes (`io_uring`, sockets, DPDK mbufs, `AF_XDP`, or raw memory descriptors) through compile-time `if constexpr (requires { ... })` trait extraction.
- **Concurrency Model**: Thread-isolated, lock-free execution. Per-connection reassembly state is stored in a `static inline thread_local` fixed-size array (`local_registry_`) of 1024 `session_context<ProtocolState, 524288>` slots, indexed directly in $O(1)$ via `connection_id % 1024`.

## 2. Data Structures, Memory Layout & Alignment
`template <typename ProtocolParser, typename ProtocolState, typename NextHandler, typename InboundEnvelope> class tcp_stream_defragmenter`:
- **Template Parameters**:
  - `ProtocolParser`: Static hardware-accelerated DFA parser class (e.g., `baremetal_parser`) exposing `static parser_status parse(std::string_view, ProtocolState&)`.
  - `ProtocolState`: Per-session protocol state container (e.g., `http_frame`) exposing `total_bytes_consumed` and `reset()`.
  - `NextHandler`: Downstream business handler supporting `.on(ProtocolState&)` (returning `bool` or `void`) or `.on_request(ProtocolState&)`.
  - `InboundEnvelope`: Network envelope type dispatched by the demuxer core.
- **Type Aliases**:
  - `using event_types = std::tuple<InboundEnvelope>;`
- **Members**:
  - `NextHandler& next_layer_`: Reference to the downstream handler.
  - `static inline thread_local std::array<session_context<ProtocolState, 524288>, 1024> local_registry_{}`: Thread-local ring of 1024 session contexts, each with a 512 KiB (`524288` bytes) reassembly buffer.

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time Envelope Trait Extraction (`on`)**:
  - **Route A** (`frame.data`, `frame.payload_length`, `frame.connection_id`): Standard binary wire wrapper framing (`io_uring` / socket buffers).
  - **Route B** (`frame.payload()`, `frame.size()`, `frame.session_index()`): Zero-copy kernel-bypass descriptor format (DPDK mbufs / `AF_XDP` frames).
  - **Route C** (fallback `frame.ptr()`, `frame.length()`, `frame.id()`): Raw memory descriptors, guarded by `static_assert(std::is_pointer_v<decltype(frame.ptr())>)`.
- **Buffer Guard & Line Wrap Rotation**:
  - Computes `ctx = local_registry_[connection_id % 1024]`.
  - If `ctx.read_offset + ctx.accumulated_bytes + incoming_length > 524288` (marked unlikely via `__builtin_expect(..., 0)`):
    - If `ctx.accumulated_bytes > 0 && ctx.read_offset > 0`, shifts unread bytes to the start of `ctx.buffer` via `std::memmove`. Otherwise resets `ctx.accumulated_bytes = 0`.
    - Resets `ctx.read_offset = 0` and calls `ctx.clear()`.
    - If `ctx.accumulated_bytes + incoming_length > 524288` still holds, resets `ctx.accumulated_bytes = 0` and returns `false` to prevent buffer overflow.
- **Incremental Parse & Dispatch Loop**:
  - Appends `incoming_data` via `std::memcpy` to `ctx.buffer + ctx.read_offset + ctx.accumulated_bytes` and increments `ctx.accumulated_bytes`.
  - While `ctx.accumulated_bytes > 0`, constructs a `std::string_view` over the unread window and invokes `ProtocolParser::parse(stream_window, ctx.protocol_state)`:
    - `parser_status::OK`: Dispatches `ctx.protocol_state` to `next_layer_.on(...)` (discarding any `bool` return) or `next_layer_.on_request(...)`, advances `ctx.read_offset += consumed`, decrements `ctx.accumulated_bytes -= consumed`, and calls `ctx.protocol_state.reset()`.
    - `parser_status::INCOMPLETE`: Breaks out of the loop to await more network data.
    - `parser_status::ERROR`: Calls `ctx.clear()` and breaks out of the loop.
  - When `ctx.accumulated_bytes == 0`, resets `ctx.read_offset = 0`.
  - Always returns `false` to comply with non-forwarding pipeline filter semantics.

## 4. Public API & Signatures
```cpp
namespace slabflux::transport {
    template <typename ProtocolParser, typename ProtocolState, typename NextHandler, typename InboundEnvelope>
    class tcp_stream_defragmenter {
    public:
        using event_types = std::tuple<InboundEnvelope>;

        explicit tcp_stream_defragmenter(NextHandler& next_layer) noexcept;
        inline bool on(InboundEnvelope& frame) noexcept;
    };
}
```
- `tcp_stream_defragmenter(NextHandler& next_layer) noexcept`: Binds the defragmenter to the downstream handler reference.
- `on(InboundEnvelope& frame) noexcept`: Defragments the inbound envelope into the thread-local session context, runs incremental protocol parsing, dispatches complete frames to `next_layer_`, and always returns `false`.

## 5. Internal Dependencies
- [`slabflux/transport/session_context.hpp`](../../../include/slabflux/transport/session_context.hpp)
- [`slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp)
