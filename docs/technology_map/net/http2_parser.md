# SlabFlux Net: HTTP/2 Parser ([`slabflux/net/http2_parser.hpp`](../../../include/slabflux/net/http2_parser.hpp))

## 1. Architectural Overview

Supporting HTTP/2 alongside HTTP/1.1 in standard server stacks typically requires maintaining separate request/event object models, allocating per-frame header maps on the heap, and duplicating downstream routing logic—increasing memory churn and maintenance surface across protocol handlers. Within `slabflux::transport`, `http2_parser` avoids that duplication by providing a zero-allocation-oriented HTTP/2 binary frame state machine with Universal Event Hydration, transcoding binary HTTP/2 frames directly into any existing HTTP/1.1 `HttpEvent` struct at compile time so downstream application routers and transport handlers consume HTTP/2 and HTTP/1.1 traffic identically.

Operating as a per-connection stateful parser, `http2_parser` consumes an in-out `std::string_view& stream`, advancing it past each complete frame. It decodes HPACK headers via `hpack_decoder` and reassembles fragmented `DATA` frames in `body_accumulator_` until `END_STREAM` (`0x01`) is observed.

## 2. Data Structures, Memory Layout & Alignment

### `class http2_parser`
- **Public Enum**:
  - `enum class status { OK, INCOMPLETE, ERROR };`
- **Private Fields**:
  - `hpack_decoder hpack_` — Stateful HPACK header decoder instance.
  - `bool preface_received_{false}` — Tracks whether the 24-byte HTTP/2 connection preface (`"PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"`) has been validated.
  - `std::string body_accumulator_` — Reassembly buffer for fragmented `DATA` frame payloads.

## 3. Algorithms, Concurrency & Invariants
1. **Connection Preface Validation**:
   - If `!preface_received_`, checks `stream` against `"PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"`. Returns `status::INCOMPLETE` if `stream.size() < preface.size()`, `status::ERROR` if `!stream.starts_with(preface)`, or consumes the preface and sets `preface_received_ = true`.
2. **Frame Loop (`while (stream.size() >= 9)`)**:
   - Decodes the 9-byte HTTP/2 frame header: 24-bit `length`, 8-bit `type`, and 8-bit `flags`.
   - Returns `status::INCOMPLETE` if `stream.size() < 9u + length`.
   - **Frame Type `1` (`HEADERS`)**:
     - Performs hermetic hydration on `out_ev`: calls `out_ev.reset()` if available via `requires`, otherwise zeroes `method`, `uri`, `header_count`, `body`, and optional `has_content_length`/`is_chunked`/`content_length`. Sets `out_ev.version = "HTTP/2.0"` if present.
     - Clears `body_accumulator_`.
     - Strips `PADDED` (`0x08`) prefix/suffix (returning `status::ERROR` on malformed padding) and `PRIORITY` (`0x20`, 5 bytes, returning `status::ERROR` if truncated).
     - Decodes HPACK headers via `hpack_.decode(hpack_data, headers)` (returning `status::ERROR` on failure).
     - Maps `:method` -> `out_ev.method`, `:path` -> `out_ev.uri`, `:authority` -> `"Host"` header, and non-pseudo headers into `out_ev.headers[out_ev.header_count++]` (returning `status::ERROR` if `header_count >= std::size(out_ev.headers)`).
   - **Frame Type `0` (`DATA`)**:
     - Strips `PADDED` (`0x08`) if set (returning `status::ERROR` on malformed padding).
     - Enforces a 16 MiB body cap (`body_accumulator_.size() + data_payload.size() > 16u * 1024u * 1024u` -> `status::ERROR`) and appends `data_payload` to `body_accumulator_`.
   - **Frame Type `3` (`RST_STREAM`)**:
     - Immediately returns `status::ERROR`.
   - Consumes `9 + length` bytes from `stream`.
3. **Stream Completion (`flags & 0x01`, `END_STREAM`)**:
   - Sets `out_ev.body = body_accumulator_`, sets `out_ev.content_length = body_accumulator_.size()` (if present), sets `out_ev.keep_alive = true` (if present), and returns `status::OK`.
   - `body_accumulator_` is retained until the next `HEADERS` frame so `out_ev.body` remains valid for the caller.
   - If the loop exits without `END_STREAM`, returns `status::INCOMPLETE`.

## 4. Public API & Signatures
- `http2_parser() = default;`
- `void reset() noexcept` — Resets `preface_received_` to `false` and clears `body_accumulator_`.
- `template <typename HttpEvent> status parse(std::string_view& stream, HttpEvent& out_ev)` — Parses HTTP/2 frames from `stream` (advancing `stream` as frames are consumed) and hydrates `out_ev`.

## 5. Internal Dependencies
- [`slabflux/transport/hpack.hpp`](../../../include/slabflux/transport/hpack.hpp)
