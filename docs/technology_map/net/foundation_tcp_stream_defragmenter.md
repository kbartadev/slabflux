# Foundation: tcp_stream_defragmenter.hpp

**Header:** [`include/slabflux/transport/tcp_stream_defragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_defragmenter.hpp)

## 1. Theoretical & Hardware Foundation
- **TCP Stream Reassembly & Framing:** TCP provides an unframed byte stream rather than message-delimited datagrams; application-layer messages can span multiple segments or arrive coalesced in a single segment. Incremental parsing over a contiguous sliding window (`std::string_view`) avoids per-message heap allocations and intermediate copies.
- **Cache-Aligned Pre-Allocated Session Pool:** Allocating all `session_context<ProtocolState, 524288>` slots up front with 64-byte alignment (`posix_memalign`) keeps session buffers off the thread stack, eliminates runtime `malloc`/`free` jitter, and provides $O(1)$ slot indexing (`connection_id % MaxConnections`).
- **Compaction on Buffer Wrap:** When `read_offset + accumulated_bytes + incoming_length` exceeds the 512 KiB (`524288`-byte) session buffer, `std::memmove` shifts only the unconsumed tail to offset `0`, preserving stream continuity without ring-buffer wrap-around copies during normal parsing.
- **Zero-Overhead Concept Dispatch:** C++20 `if constexpr (requires { ... })` adapts heterogeneous `InboundEnvelope` and `NextHandler` interfaces at compile time without virtual dispatch or vtable cache misses.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/transport/tcp_stream_defragmenter.hpp`](../../../include/slabflux/transport/tcp_stream_defragmenter.hpp)
- **Verified Symbols & Invariants:**
  - `template <typename ProtocolState, std::size_t MaxConnections = 1024> class alignas(64) slabflux::transport::session_storage_registry`:
    - Heap-allocates `MaxConnections` instances of `session_context<ProtocolState, 524288>` using `posix_memalign(&raw_mem, 64, ...)` and placement `new`; non-copyable.
    - `get_context(std::size_t connection_id) noexcept` (`SLAB_FORCE_INLINE`): Returns `contexts_[connection_id % MaxConnections]`.
  - `template <typename ProtocolParser, typename ProtocolState, typename NextHandler, typename InboundEnvelope> class slabflux::transport::tcp_stream_defragmenter`:
    - `using event_types = std::tuple<InboundEnvelope>;` for compile-time `core::demuxer` registration.
    - `on(InboundEnvelope& frame) noexcept`: Extracts payload pointer, length, and connection ID via `if constexpr (requires { ... })`; guards the `524288`-byte buffer boundary; appends incoming bytes via `std::memcpy`; loops `ProtocolParser::parse(stream_window, ctx.protocol_state)` handling `parser_status::OK` (forwarding to `next_layer_.on` or `next_layer_.on_request`, advancing `read_offset`, decrementing `accumulated_bytes`, and resetting `protocol_state`), `parser_status::INCOMPLETE`, and `parser_status::ERROR` (`ctx.clear()`).

## 3. References
1. **Langdale, G., & Lemire, D.** (2019). *Parsing Gigabytes of JSON per Second*. The VLDB Journal. (Foundational research for SIMD delimiter scanning).
2. **Postel, J.** (1981). *Transmission Control Protocol (RFC 793)*. IETF.
