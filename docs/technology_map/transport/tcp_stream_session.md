# SlabFlux Transport: TCP Stream Session ([`slabflux/transport/tcp_stream_session.hpp`](../../../include/slabflux/transport/tcp_stream_session.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** TCP exposes a continuous byte stream rather than discrete application messages, so a single inbound read can contain partial frames, multiple back-to-back frames, or frame boundaries split across packets. Naive stream-reassembly implementations allocate per-connection `std::vector` or `std::string` buffers on the heap, resize dynamically as fragments arrive, or hardcode L7 protocol logic—introducing heap-allocation jitter, cache misses, and branch-heavy parsing overhead on the hot path. Furthermore, compacting unread bytes in a linear buffer (`std::memmove`) invalidates any interior pointers or `std::string_view`s held by an incremental parser unless the parser state is explicitly reset.
- **What It Is For & Where It Fits:** `tcp_stream_session` is the stateless Layer-4/5 stream reassembly and framing policy in `slabflux::transport`. Upstream, the demuxer core dispatches `InboundEnvelope` events into `process_stream(ctx, frame)`, while all per-connection mutable state lives externally in a fixed-capacity `session_context<ProtocolState, BufferCapacity>`. Downstream, `tcp_stream_session` drives a compile-time `ProtocolParser::parse` over the contiguous `ctx.buffer` window, compacts unread tails via `stabilize_matrix_boundary` (resetting `ProtocolState` to prevent dangling views), purges oversized stalled fragments (>40% of `BufferCapacity`), and dispatches complete L7 frames to `BusinessHandler::on_request`. Use it whenever a stream transport must reassemble variable-length L7 frames with zero per-message heap allocations and static parser/handler binding.

## 1. Architectural Overview
Namespace: `slabflux::transport`

`tcp_stream_session` is a stateless Layer-4/5 stream execution policy. It is decoupled from specific Layer-7 structures and works with any compile-time protocol parser and state pair.

- **Role in SlabFlux**: Bridges raw inbound frame envelopes from the demuxer core into a per-session [`session_context`](session_context.md), performs linear stream reassembly and buffer compaction (matrix realignment), drives incremental protocol parsing via `ProtocolParser::parse`, and dispatches complete L7 requests to `BusinessHandler::on_request`.
- **Execution & Memory Model**: Stateless policy object holding only a reference to `BusinessHandler& business_logic_`. All mutable per-connection state resides externally in the passed `session_context<ProtocolState, BufferCapacity>&`. Hot-path methods are annotated with `SLAB_FORCE_INLINE` and branch hints (`SL_EXPECT_FALSE`).

## 2. Data Structures, Memory Layout & Alignment

### `template <typename ProtocolParser, typename ProtocolState, typename BusinessHandler, typename InboundEnvelope, std::size_t BufferCapacity = 524288> class tcp_stream_session`

- **Template Parameters**:
  - `ProtocolParser`: Static parser type (e.g., `baremetal_parser`) providing `static parser_status parse(std::string_view, ProtocolState&)`.
  - `ProtocolState`: Parsing state container matching `ProtocolParser` (e.g., `http_frame`), embedded in `session_context`.
  - `BusinessHandler`: Downstream domain engine exposing `on_request(ProtocolState&)`.
  - `InboundEnvelope`: Structural event layout dispatched by the demuxer core.
  - `BufferCapacity`: Arena capacity in bytes for `session_context`; defaults to `524288` (512 KiB).
- **Type Aliases**:
  - `using event_types = std::tuple<InboundEnvelope>;`
- **Private Members**:
  - `BusinessHandler& business_logic_;`
- **Compile-Time Constraints**:
  - `InboundEnvelope` payload extraction uses `if constexpr` to support three layouts:
    1. Public fields `frame.data` and `frame.payload_length`.
    2. Accessor methods `frame.payload()` and `frame.size()`.
    3. Fallback accessor methods `frame.ptr()` and `frame.length()`, guarded by `static_assert(std::is_pointer_v<decltype(frame.ptr())>, "InboundEnvelope must expose a contiguous memory pointer")`.
  - `reset_protocol_state` uses `if constexpr (requires(ProtocolState s) { s.reset(); })` to invoke `state.reset()`, or falls back to `state = ProtocolState{}`.

## 3. Algorithms, Concurrency & Invariants

### Stream Processing Pipeline (`process_stream`)
1. **Envelope Extraction**: Resolves `const char* incoming_data` and `std::size_t incoming_length` from `frame` at compile time.
2. **Boundary Stabilization (Matrix Realignment)**:
   - If `SL_EXPECT_FALSE(ctx.read_offset + ctx.accumulated_bytes + incoming_length > BufferCapacity)`, calls `stabilize_matrix_boundary(ctx)` to compact unread bytes to index `0`.
   - If `SL_EXPECT_FALSE(ctx.accumulated_bytes + incoming_length > BufferCapacity)` still holds after compaction, the incoming data cannot fit in `BufferCapacity`; `ctx.accumulated_bytes` is reset to `0` and `process_stream` returns early.
3. **Signal Ingestion**: Copies `incoming_length` bytes via `std::memcpy` to `ctx.buffer + ctx.read_offset + ctx.accumulated_bytes` and advances `ctx.accumulated_bytes += incoming_length`.
4. **Transition Crawl**:
   - Loops while `ctx.accumulated_bytes > 0`, invoking `apply_transition_step(ctx)`.
   - When `apply_transition_step(ctx)` returns `false`, applies the **Chaos Guard**: if `SL_EXPECT_FALSE(ctx.accumulated_bytes > (BufferCapacity * 2 / 5))` (a truncated/zombie fragment exceeds 40% of `BufferCapacity`), calls `ctx.clear()` to purge the session, then breaks out of the loop.
   - After the loop, if `ctx.accumulated_bytes == 0`, resets `ctx.read_offset = 0`.

### Matrix Realignment (`stabilize_matrix_boundary`)
- If `ctx.accumulated_bytes > 0 && ctx.read_offset > 0`, shifts unread bytes to the start of `ctx.buffer` using `std::memmove(ctx.buffer, ctx.buffer + ctx.read_offset, ctx.accumulated_bytes)`. Otherwise sets `ctx.accumulated_bytes = 0`.
- Resets `ctx.read_offset = 0`.
- **Pointer/View Invalidation Invariant**: Mandatory call to `reset_protocol_state(ctx.protocol_state)` after `std::memmove`. Any pointers or `std::string_view`s inside `protocol_state` referencing `ctx.buffer` are invalidated by the move; resetting ensures the parser restarts cleanly on the shifted data rather than accessing dangling pointers.

### Single Transition Step (`apply_transition_step`)
- Constructs `std::string_view window(ctx.buffer + ctx.read_offset, ctx.accumulated_bytes)`.
- Invokes `parser_status status = ProtocolParser::parse(window, ctx.protocol_state)`.
- **`parser_status::OK`**: Calls `business_logic_.on_request(ctx.protocol_state)`, advances `ctx.read_offset += consumed` and decrements `ctx.accumulated_bytes -= consumed` (where `consumed = ctx.protocol_state.total_bytes_consumed`), resets `ctx.protocol_state`, and returns `true`.
- **`parser_status::ERROR`**: Calls `ctx.clear()` and returns `false`.
- **Other statuses (incomplete frame)**: Returns `false` without clearing `ctx`.

## 4. Public API & Signatures

```cpp
namespace slabflux::transport {

template <
    typename ProtocolParser,
    typename ProtocolState,
    typename BusinessHandler,
    typename InboundEnvelope,
    std::size_t BufferCapacity = 524288>
class tcp_stream_session {
public:
    using event_types = std::tuple<InboundEnvelope>;

    explicit tcp_stream_session(BusinessHandler& handler) noexcept;

    SLAB_FORCE_INLINE void process_stream(
        session_context<ProtocolState, BufferCapacity>& ctx,
        InboundEnvelope& frame) noexcept;
};

} // namespace slabflux::transport
```

- **`explicit tcp_stream_session(BusinessHandler& handler) noexcept`**: Binds the session execution policy to the downstream `BusinessHandler` instance.
- **`void process_stream(session_context<ProtocolState, BufferCapacity>& ctx, InboundEnvelope& frame) noexcept`**: Ingests an `InboundEnvelope` into `ctx`, compacts the buffer if needed, drives `ProtocolParser::parse` until no complete frames remain or an error occurs, and dispatches complete frames to `handler.on_request(...)`.

## 5. Internal Dependencies
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
- [`slabflux/transport/session_context.hpp`](../../../include/slabflux/transport/session_context.hpp)
- [`slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp)
