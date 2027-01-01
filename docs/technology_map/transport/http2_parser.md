# SlabFlux Transport: HTTP/2 Parser ([`slabflux/transport/http2_parser.hpp`](../../../include/slabflux/transport/http2_parser.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard HTTP/2 implementations typically allocate heap objects per frame or per stream, rely on virtual dispatch or callback allocations to bridge multiplexed frames into application handlers, and can leave servers vulnerable to unbounded buffering on fragmented `HEADERS`/`CONTINUATION` or `DATA` sequences.
- **What It Is For & Where It Fits:** `http2_parser` is a stateful, per-connection HTTP/2 binary protocol state machine in `slabflux::transport` that validates the RFC 7540 connection preface and frame invariants, decodes HPACK headers via `hpack_decoder`, enforces bounded reassembly (`header_accumulator_` at 64 KiB, `body_accumulator_` at 16 MiB), and hydrates the same `HttpEvent` structures (such as `http_request_event` or `http_frame`) used by SlabFlux's HTTP/1.1 parsers via `if constexpr` introspection. Upstream connection/session layers feed raw `std::string_view` byte streams into `parse()`, and downstream routers/handlers consume the hydrated event without HTTP/2-specific code. Use it when handling HTTP/2 connections while reusing existing HTTP/1.1-style event handlers.

## 1. Architectural Overview
- **Namespace**: `slabflux::transport`
- **Role in SlabFlux**: HTTP/2 binary protocol state machine (`http2_parser`) with universal event hydration. It transcodes binary HTTP/2 multiplexed streams directly into the same event/frame structures used by SlabFlux's HTTP/1.1 parsers (e.g., `http_request_event`, `http_frame`), enabling reuse of existing application routers and downstream handlers.
- **Execution & Memory Model**: Stateful per-connection parser owning an `hpack_decoder` (`hpack_`), a `body_accumulator_` (`std::string`) for reassembling fragmented `DATA` frames, and a `header_accumulator_` (`std::string`) for reassembling fragmented `HEADERS`/`CONTINUATION` sequences. Uses `if constexpr (requires { ... })` compile-time introspection to hydrate arbitrary `HttpEvent` types without virtual dispatch.
- **Concurrency Model**: Per-connection stateful instance; intended to be owned by a single connection/session thread.

## 2. Data Structures, Memory Layout & Alignment
`class http2_parser`:
- **Nested Types**:
  - `enum class status { OK, INCOMPLETE, ERROR };`
- **Private State**:
  - `hpack_decoder hpack_`: Stateful HPACK decoder for the connection.
  - `bool preface_received_{false}`: Tracks receipt of the 24-byte HTTP/2 client connection preface (`"PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"`).
  - `std::string body_accumulator_`: Reassembly buffer for `DATA` frame payloads (capped at 16 MiB).
  - `bool expecting_continuation_{false}`: Enforces RFC 7540 ordering when a `HEADERS` frame lacks `END_HEADERS`.
  - `uint32_t continuation_stream_id_{0}`: Stream ID expected on subsequent `CONTINUATION` frames.
  - `bool end_stream_pending_{false}`: Records `END_STREAM` (`0x01`) seen on `HEADERS` while awaiting `END_HEADERS` (`0x04`).
  - `std::string header_accumulator_`: Reassembly buffer for fragmented `HEADERS`/`CONTINUATION` HPACK blocks (capped at 64 KiB).

## 3. Algorithms, Concurrency & Invariants
- **Connection Preface Validation**:
  - Before frame processing, checks for `"PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"`. Returns `status::INCOMPLETE` if fewer bytes are available, `status::ERROR` on mismatch, or consumes the preface and sets `preface_received_ = true`.
- **Frame Loop & RFC 7540 Structural Validation**:
  - Requires at least 9 bytes for the frame header and `9u + length` bytes for the full frame; otherwise returns `status::INCOMPLETE`.
  - Enforces `expecting_continuation_`: if active, any frame other than `CONTINUATION` (`0x09`) returns `status::ERROR`.
  - **`HEADERS` (`0x01`)**: Rejects `stream_id == 0`. Strips optional `PADDED` (`0x08`) and `PRIORITY` (`0x20`, 5 bytes) fields with bounds checks. Records `END_STREAM` (`0x01`). If `END_HEADERS` (`0x04`) is set, resets `out_ev` (hermetic hydration), sets `version = "HTTP/2.0"` if present, clears `body_accumulator_`, decodes HPACK headers, maps `:method` -> `method`, `:path` -> `uri`, `:authority` -> `"Host"`, and non-pseudo headers into `out_ev.headers`. If `END_HEADERS` is not set, buffers up to `65536u` bytes into `header_accumulator_` and sets `expecting_continuation_ = true`.
  - **`CONTINUATION` (`0x09`)**: Validates `stream_id == continuation_stream_id_` and `header_accumulator_.size() + payload.size() <= 65536u`. Appends payload; when `END_HEADERS` (`0x04`) arrives, resets `out_ev`, clears `body_accumulator_`, decodes `header_accumulator_`, and clears `expecting_continuation_`.
  - **`DATA` (`0x00`)**: Rejects `stream_id == 0`. Strips optional `PADDED` (`0x08`) padding. Enforces a 16 MiB (`16u * 1024u * 1024u`) body limit in `body_accumulator_`. On `END_STREAM` (`0x01`), assigns `out_ev.body = body_accumulator_`, populates `content_length` and `keep_alive = true` if supported, and returns `status::OK`.
  - **`RST_STREAM` (`0x03`) / `GOAWAY` (`0x07`)**: Immediately returns `status::ERROR`.
  - **Control Frames**: Validates RFC 7540 invariants before skipping: `SETTINGS` (`0x04`: `stream_id == 0 && length % 6 == 0`), `PING` (`0x06`: `stream_id == 0 && length == 8`), `WINDOW_UPDATE` (`0x08`: `length == 4`), `PRIORITY` (`0x02`: `stream_id != 0 && length == 5`).

## 4. Public API & Signatures
```cpp
namespace slabflux::transport {
    class http2_parser {
    public:
        enum class status { OK, INCOMPLETE, ERROR };

        http2_parser() = default;
        void reset() noexcept;

        template <typename HttpEvent>
        status parse(std::string_view& stream, HttpEvent& out_ev);
    };
}
```
- `reset() noexcept`: Resets preface, continuation, and accumulator state (preserves `hpack_` dynamic table).
- `parse(std::string_view& stream, HttpEvent& out_ev)`: Incrementally parses HTTP/2 frames from `stream`, advancing `stream` past consumed frames and hydrating `out_ev` when a complete request stream (`END_STREAM`) finishes.

## 5. Internal Dependencies
- [`slabflux/transport/hpack.hpp`](../../../include/slabflux/transport/hpack.hpp)
