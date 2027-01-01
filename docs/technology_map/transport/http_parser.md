# SlabFlux Transport: Scalar HTTP Parser ([`http.hpp`](../../../include/slabflux/transport/http.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** General-purpose HTTP/1.1 parsers allocate per-header strings and dynamic containers, carry per-connection state overhead even when requests arrive contiguous in memory, or omit strict single-shot validation against HTTP request smuggling (e.g., malformed `Content-Length`, embedded CRLF, or unsupported `Transfer-Encoding: chunked`).
- **What It Is For & Where It Fits:** `http_parser` is a stateless, single-shot HTTP/1.1 DFA parser in `slabflux::transport` that slices a contiguous raw network buffer directly into a zero-copy `http_request_event` POD (`std::string_view` fields and a fixed `std::array<http_header, 16>`). It sits at the L7 ingress boundary for contiguous buffers (such as `AF_XDP` rings, IPC shared memory, or internal microservices) and feeds `http_request_event` to downstream handlers. Use it when the entire HTTP/1.x request is contiguous in memory; for fragmented TCP streams, use `baremetal_parser` or `tcp_stream_defragmenter` instead.

## 1. Architectural Overview
- **Namespace**: `slabflux::transport`
- **Role in SlabFlux**: Foundational, single-shot HTTP/1.1 Deterministic Finite Automaton (DFA) parser (`http_parser`) and zero-copy `http_request_event` POD structure. Designed for environments where the entire HTTP request is contiguous in memory (e.g., internal microservices, `AF_XDP` rings, or IPC shared memory).
- **Execution & Memory Model**: Zero-copy, zero-allocation, stateless (amnesiac) single-shot execution. Processes the raw network buffer byte-by-byte, mapping `std::string_view` slices directly onto the underlying buffer. Headers are stored in a fixed-size `std::array<http_header, 16>`.
- **Concurrency Model**: `http_parser::parse` is a static `noexcept` method with no shared mutable state; thread-safe across concurrent threads.

## 2. Data Structures, Memory Layout & Alignment
- `struct http_request_event`:
  - `uint32_t connection_id`: Connection identifier.
  - `std::string_view method`: HTTP method slice.
  - `std::string_view uri`: Request target URI slice.
  - `static constexpr size_t MAX_HEADERS = 16`: Maximum number of parsed headers per request.
  - `std::array<http_header, MAX_HEADERS> headers`: Fixed-capacity header array.
  - `size_t header_count{0}`: Number of populated entries in `headers`.
  - `std::string_view body`: Request body slice.
  - `bool keep_alive{true}`: HTTP/1.1 connection persistence flag (defaults to `true`).
  - `size_t content_length{0}`: Parsed `Content-Length` value.
  - `size_t bytes_consumed{0}`: Total bytes consumed from `raw_buffer` (headers + body).
- `class http_parser`:
  - Private `enum class state { METHOD, URI, VERSION, HEADER_KEY, HEADER_VALUE, BODY, DONE };`.

## 3. Algorithms, Concurrency & Invariants
- **Single-Shot DFA State Transitions**:
  - `METHOD`: Skips leading `\r` or `\n` empty lines (RFC 7230 §3.5); terminates on `' '` (rejects empty method).
  - `URI`: Terminates on `' '` (rejects empty URI or premature `\r`/`\n` without HTTP version).
  - `VERSION`: Consumes through `\n` (rejects empty version or bare `\r\n`).
  - `HEADER_KEY`: Empty line (`\r\n` or `\n`) ends headers, checks `out_event.content_length <= available` (excluding a single trailing `'\0'` if present), slices `out_event.body`, sets `out_event.bytes_consumed`, and returns `true`. On `':'`, validates `header_count < MAX_HEADERS`, non-empty key, `key_len <= 64`, printable ASCII (`0x21..0x7E`, no spaces/control chars), and rejects a `"Host"` followed immediately by `"injected"` (CRLF injection guard).
  - `HEADER_VALUE`: On `\n`, strips trailing `\r`, trims leading/trailing OWS (`' '` and `'\t'`), rejects embedded `\r`/`\n` (CRLF injection guard), and performs case-insensitive header semantic checks:
    - `Content-Length`: Parsed via `std::from_chars`; rejects non-numeric values or trailing garbage (`ec != std::errc{} || p != value.data() + value.size()`) to prevent HTTP request smuggling.
    - `Connection`: Sets `keep_alive = false` on `"close"`, `true` on `"keep-alive"`.
    - `Transfer-Encoding`: Rejects if value case-insensitively contains `"chunked"` (chunked encoding is unsupported in this single-shot parser).
- **Operational Limitations**:
  - Assumes the complete HTTP request is present in `raw_buffer`; returns `false` on fragmented/incomplete input without preserving state. For fragmented traffic, use `baremetal_parser` or `tcp_stream_defragmenter`.

## 4. Public API & Signatures
```cpp
namespace slabflux::transport {
    struct http_request_event { ... };

    class http_parser {
    public:
        static bool parse(const char* raw_buffer, size_t length, http_request_event& out_event) noexcept;
    };
}
```
- `parse(const char* raw_buffer, size_t length, http_request_event& out_event) noexcept`: Parses a complete HTTP/1.x request from `raw_buffer` into `out_event`; returns `true` on valid complete request, `false` on malformed syntax, security violation, or incomplete data.

## 5. Internal Dependencies
- `../core.hpp`
- [`slabflux/meta.hpp`](../../../include/slabflux/meta.hpp)
- [`slabflux/transport/http_frame.hpp`](../../../include/slabflux/transport/http_frame.hpp)
