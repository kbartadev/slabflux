# Blueprint: tcp_stream_defragmenter.hpp

**Header:** [`include/slabflux/transport/tcp_stream_defragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_defragmenter.hpp)

## 1. Architectural Role
`tcp_stream_defragmenter` is the stateless L4/L5 stream boundary defragmentation engine in `slabflux::transport`. It reassembles arbitrary-length inbound TCP byte chunks into complete application protocol messages using a per-connection 524,288-byte (`512 KiB`) `session_context` buffer and an incremental `ProtocolParser`, then dispatches parsed messages to `NextHandler`.

## 2. Core Components & API Quick-Reference
- **`template <typename ProtocolState, std::size_t MaxConnections = 1024> class alignas(64) session_storage_registry`** (`namespace slabflux::transport`):
  - Allocates `MaxConnections` instances of `session_context<ProtocolState, 524288>` on the heap via `posix_memalign` (64-byte aligned) and placement `new`; throws `std::bad_alloc` on allocation failure. Non-copyable.
  - `SLAB_FORCE_INLINE session_context<ProtocolState, 524288>& get_context(std::size_t connection_id) noexcept` — Returns `contexts_[connection_id % MaxConnections]`.
- **`template <typename ProtocolParser, typename ProtocolState, typename NextHandler, typename InboundEnvelope> class tcp_stream_defragmenter`**:
  - `using event_types = std::tuple<InboundEnvelope>;` — Exposes event interest for `core::demuxer` tuple registration.
  - `explicit tcp_stream_defragmenter(NextHandler& next_layer, session_storage_registry<ProtocolState, 1024>& registry) noexcept`
  - `inline bool on(InboundEnvelope& frame) noexcept`:
    - Extracts `(incoming_data, incoming_length, connection_id)` at compile time via `if constexpr` from any of three `InboundEnvelope` interfaces:
      1. `.data`, `.payload_length`, `.connection_id`
      2. `.payload()`, `.size()`, `.session_index()`
      3. `.ptr()`, `.length()`, `.id()`
    - Appends incoming bytes to `ctx.buffer + ctx.read_offset + ctx.accumulated_bytes` (with capacity guard at `524288` bytes).
    - Loops while `ctx.accumulated_bytes > 0`, invoking `ProtocolParser::parse(std::string_view(ctx.buffer + ctx.read_offset, ctx.accumulated_bytes), ctx.protocol_state)`:
      - `parser_status::OK`: forwards `ctx.protocol_state` via `next_layer_.on(ctx.protocol_state)` (or `next_layer_.on_request(ctx.protocol_state)`), advances `ctx.read_offset` by `ctx.protocol_state.total_bytes_consumed`, decrements `ctx.accumulated_bytes`, and calls `ctx.protocol_state.reset()`.
      - `parser_status::INCOMPLETE`: breaks and retains unparsed bytes for the next chunk.
      - `parser_status::ERROR`: calls `ctx.clear()` and breaks.
    - Resets `ctx.read_offset = 0` when `ctx.accumulated_bytes == 0`. Always returns `false`.

## 3. Integration & Constraints
- **Fixed Capacity & Thread Pinning:** `session_storage_registry` is non-copyable and `alignas(64)`; `tcp_stream_defragmenter` hardcodes `session_storage_registry<ProtocolState, 1024>` and a `524288`-byte per-session buffer. Connection IDs wrap modulo `1024`, so callers must ensure active connection IDs do not collide.
- **Buffer Overflow Behavior:** If `ctx.read_offset + ctx.accumulated_bytes + incoming_length > 524288`, the handler compacts via `std::memmove` and calls `ctx.clear()` before rechecking `accumulated_bytes + incoming_length > 524288`.
- **Parser & Handler Contracts:** `ProtocolParser::parse(std::string_view, ProtocolState&)` must return `parser_status` and populate `ProtocolState::total_bytes_consumed` and `reset()`.
- **Related Files:**
  - Header: [`include/slabflux/transport/tcp_stream_defragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_defragmenter.hpp)
  - Sibling & Foundation Docs: [`tcp_stream_defragmenter.md`](tcp_stream_defragmenter.md), [`foundation_tcp_stream_defragmenter.md`](foundation_tcp_stream_defragmenter.md), [`session_context.md`](../transport/session_context.md), [`baremetal_parser.md`](../transport/baremetal_parser.md)
