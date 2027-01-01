# SlabFlux Net: TCP Stream Defragmenter ([`slabflux/transport/tcp_stream_defragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_defragmenter.hpp))

## 1. Architectural Overview
Unlike UDP datagrams, TCP delivers an unstructured, fragmented byte stream in which application messages may span multiple segments or arrive coalesced in a single segment. Naive defragmenters allocate per-connection buffers on the hot path or place large staging buffers in thread-local storage, risking heap jitter and stack overflow.

In `slabflux::transport`, `tcp_stream_defragmenter` acts as a zero-allocation-on-hot-path L4/L5 stream boundary defragmentation engine. It integrates directly with `core::demuxer` via `using event_types = std::tuple<InboundEnvelope>` and pre-allocates 64-byte-aligned 512 KB `session_context<ProtocolState, 524288>` slots in `session_storage_registry` during initialization, isolating hot-path execution from heap allocations and TLS stack overflow. On each inbound payload from `tcp_gateway` (or `core::demuxer`), it appends bytes into the connection's 512 KB sliding buffer, drives an incremental `ProtocolParser::parse` loop, and dispatches complete `ProtocolState` frames to `NextHandler` (`on()` or `on_request()`).

## 2. Data Structures, Memory Layout & Alignment
### `template <typename ProtocolState, std::size_t MaxConnections = 1024> class alignas(64) session_storage_registry`
- **Members:**
  - `session_context<ProtocolState, 524288>* contexts_` — Heap-allocated via `posix_memalign(&raw_mem, 64, sizeof(session_context<ProtocolState, 524288>) * MaxConnections)` and placement-constructed.
- **Constraints:** Non-copyable (`delete`d copy constructor and copy assignment).

### `template <typename ProtocolParser, typename ProtocolState, typename NextHandler, typename InboundEnvelope> class tcp_stream_defragmenter`
- **Type Aliases:**
  - `using event_types = std::tuple<InboundEnvelope>` — Compile-time demuxer event registration.
- **Members:**
  - `NextHandler& next_layer_` — Downstream handler receiving parsed `ProtocolState` via `on()` or `on_request()`.
  - `session_storage_registry<ProtocolState, 1024>& registry_` — Reference to the thread-isolated session context pool.

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time Envelope Extraction (`on`):** Uses `if constexpr` to extract `(incoming_data, incoming_length, connection_id)` from `InboundEnvelope` via:
  1. Public fields `frame.data`, `frame.payload_length`, `frame.connection_id`; or
  2. Methods `frame.payload()`, `frame.size()`, `frame.session_index()`; or
  3. Fallback methods `frame.ptr()`, `frame.length()`, `frame.id()` (guarded by `static_assert(std::is_pointer_v<decltype(frame.ptr())>)`).
- **Buffer Compaction & Overflow Guard:**
  - Looks up `ctx = registry_.get_context(connection_id)` (`connection_id % MaxConnections`).
  - If `ctx.read_offset + ctx.accumulated_bytes + incoming_length > 524288` (`__builtin_expect(..., 0)`): compacts unconsumed bytes to offset `0` via `std::memmove` if `ctx.accumulated_bytes > 0 && ctx.read_offset > 0`, resets `ctx.read_offset = 0`, calls `ctx.clear()`, and returns `false` if the incoming payload still exceeds `524288` bytes.
- **Incremental Parse & Handoff Loop:**
  - Appends `incoming_data` to `ctx.buffer + ctx.read_offset + ctx.accumulated_bytes` via `std::memcpy`.
  - Loops while `ctx.accumulated_bytes > 0`, constructing `std::string_view stream_window(ctx.buffer + ctx.read_offset, ctx.accumulated_bytes)` and invoking `ProtocolParser::parse(stream_window, ctx.protocol_state)`:
    - `parser_status::OK`: Dispatches `next_layer_.on(ctx.protocol_state)` (if available) or `next_layer_.on_request(ctx.protocol_state)`, advances `ctx.read_offset += consumed`, decrements `ctx.accumulated_bytes -= consumed`, and calls `ctx.protocol_state.reset()`.
    - `parser_status::INCOMPLETE`: Breaks out of the loop to await more TCP bytes.
    - `parser_status::ERROR`: Calls `ctx.clear()` and breaks.
  - Resets `ctx.read_offset = 0` whenever `ctx.accumulated_bytes == 0`.

## 4. Public API & Signatures
### `session_storage_registry`
- `explicit session_storage_registry()` — Allocates 64-byte-aligned memory for `MaxConnections` contexts and clears each slot; throws `std::bad_alloc` on allocation failure.
- `~session_storage_registry() noexcept` — Explicitly destructs each `session_context` and frees the aligned buffer.
- `SLAB_FORCE_INLINE session_context<ProtocolState, 524288>& get_context(std::size_t connection_id) noexcept` — Returns `contexts_[connection_id % MaxConnections]`.

### `tcp_stream_defragmenter`
- `explicit tcp_stream_defragmenter(NextHandler& next_layer, session_storage_registry<ProtocolState, 1024>& registry) noexcept` — Binds the downstream handler and session registry.
- `inline bool on(InboundEnvelope& frame) noexcept` — Appends inbound segment bytes, runs incremental parsing, dispatches complete frames to `next_layer_`, and returns `false`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/transport/session_context.hpp`](../../../include/slabflux/transport/session_context.hpp)
- [`slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp)
