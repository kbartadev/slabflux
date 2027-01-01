# SlabFlux Transport: HTTP Suite ([`slabflux/transport/http_suite.hpp`](../../../include/slabflux/transport/http_suite.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Routing every incoming L4 TCP segment back through a general-purpose demuxer or allocating dynamic per-connection reassembly buffers introduces heap jitter, cache misses, and unnecessary dispatch overhead on linear L7 HTTP streams.
- **What It Is For & Where It Fits:** `tcp_stream_session` (in `http_suite.hpp`) is a linear L7 stream processor in `slabflux::transport` that subscribes to `raw_tcp_frame` within `core::demuxer`, reassembles incoming bursts into a cache-line-aligned (`alignas(64)`) fixed-capacity `session_buffer_` (default 512 KiB), detects `"\r\n\r\n"` header termination, and dispatches `http_request_event` inline to a downstream `HttpBusinessHandler::on_request()` without re-entering the demuxer. Use it when wiring L4 `raw_tcp_frame` streams directly to a single-threaded L7 HTTP business handler.

## 1. Architectural Overview
- **Namespace**: `slabflux::transport`
- **Role in SlabFlux**: Linear L7 stream processor (`tcp_stream_session`) acting as a regular handler within the `core::demuxer` pipeline matrix. Reassembles incoming `raw_tcp_frame` bursts into a per-session buffer and dispatches parsed `http_request_event` objects directly to a downstream `HttpBusinessHandler` via an inline call, bypassing the core demuxer for linear application routing.
- **Execution & Memory Model**: Uses a fixed-capacity, cache-line-aligned (`alignas(64)`) stack/member buffer (`session_buffer_[BufferCapacity]`, default 512 KiB) with zero dynamic heap allocation.
- **Concurrency Model**: Stateful per-session instance; intended for single-threaded ownership within a reactor/demuxer execution lane.

## 2. Data Structures, Memory Layout & Alignment
`template <typename HttpBusinessHandler, std::size_t BufferCapacity = 524288> class tcp_stream_session`:
- **Template Parameters**:
  - `HttpBusinessHandler`: Downstream handler exposing `on_request(http_request_event&)`.
  - `BufferCapacity`: Static session buffer size in bytes (default `524288`, 512 KiB).
- **Type Aliases**:
  - `using event_types = std::tuple<raw_tcp_frame>;` (declares demuxer subscription to `raw_tcp_frame`).
- **Private Members**:
  - `HttpBusinessHandler& business_logic_`: Reference to the downstream business handler.
  - `alignas(64) char session_buffer_[BufferCapacity]`: Cache-line-aligned stream reassembly buffer.
  - `std::size_t accumulated_bytes_{0}`: Current number of buffered bytes in `session_buffer_`.

## 3. Algorithms, Concurrency & Invariants
- **Overflow Guard**:
  - In `on(raw_tcp_frame& frame)`, checks `accumulated_bytes_ + frame.payload_length > BufferCapacity` (hinted unlikely via `__builtin_expect(..., 0)`). If exceeded, resets `accumulated_bytes_ = 0` to guard against buffer overflow.
- **Boundary Detection & Dispatch**:
  1. Appends `frame.data` (`frame.payload_length` bytes) to `session_buffer_ + accumulated_bytes_` via `std::memcpy` and increments `accumulated_bytes_`.
  2. Searches `std::string_view(session_buffer_, accumulated_bytes_)` for `"\r\n\r\n"`. If not found (`std::string_view::npos`), returns immediately to await the next burst.
  3. Constructs an `http_request_event request` and invokes `business_logic_.on_request(request)` inline.
  4. Shifts any trailing bytes after `header_end + 4` back to index `0` using `std::memmove` and updates `accumulated_bytes_`, or resets `accumulated_bytes_ = 0` if all bytes were consumed.

## 4. Public API & Signatures
```cpp
namespace slabflux::transport {
    template <typename HttpBusinessHandler, std::size_t BufferCapacity = 524288>
    class tcp_stream_session {
    public:
        using event_types = std::tuple<raw_tcp_frame>;

        explicit tcp_stream_session(HttpBusinessHandler& handler) noexcept;
        inline void on(raw_tcp_frame& frame) noexcept;
    };
}
```
- `tcp_stream_session(HttpBusinessHandler& handler) noexcept`: Constructs the session bound to `handler`.
- `on(raw_tcp_frame& frame) noexcept`: Buffers the incoming L4 frame, detects `"\r\n\r\n"` header termination, dispatches `http_request_event` to `business_logic_.on_request(request)`, and compacts trailing bytes.

## 5. Internal Dependencies
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
- [`slabflux/transport/http.hpp`](../../../include/slabflux/transport/http.hpp)
