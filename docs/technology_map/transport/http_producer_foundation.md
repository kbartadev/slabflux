# Foundation: Zero-Allocation HTTP Producer

**Header:** [`include/slabflux/transport/http_producer.hpp`](../../../include/slabflux/transport/http_producer.hpp)

## 1. Theoretical & Hardware Foundation
Generating outbound HTTP payloads with `std::ostringstream`, `snprintf`, or `std::string` concatenation introduces dynamic heap allocations, locale-dependent formatting overhead, and unpredictable latency spikes.

`http_producer` (HTTP/1.1) and `http2_producer` (HTTP/2) are **in-place, zero-allocation serializers** that write directly into a caller-owned `char* SLAB_RESTRICT` outbound buffer:
- **Pointer Aliasing Elimination (`SLAB_RESTRICT`)**: Marking `buffer_` with `SLAB_RESTRICT` (`__restrict__` / `__restrict`) informs the compiler that the outbound buffer does not alias input `std::string_view` slices, enabling direct `std::memcpy` emission without redundant reloads.
- **Branch-Predicted Bounds Checks**: `ensure_capacity(size_t required_bytes)` uses `SL_EXPECT_TRUE(required_bytes <= capacity_ - cursor_)`, and callers guard writes with `SL_EXPECT_FALSE(!ensure_capacity(...))`, keeping the common serialization path straight-line in the instruction cache.
- **CRLF Injection & Integer Overflow Guards**: `start_request`, `start_response`, and `add_header` scan inputs for `'\r'` and `'\n'` to prevent HTTP request smuggling and response splitting, and check for `size_t` addition overflow before capacity checks.
- **Locale-Independent Numeric Formatting**: Status codes, `Content-Length`, and chunked hex sizes are formatted directly into `buffer_` using `std::to_chars` with zero heap allocation.
- **Zero-Allocation HTTP/2 Framing**: `http2_producer` reserves the 9-byte HTTP/2 frame header in `begin_headers`, encodes HPACK integers and literals (`encode_hpack_int`, `encode_hpack_string`, indexed `:status` 200/204 shortcuts), and backfills frame length, type, flags, and `stream_id_` in `end_headers`, alongside `add_data`, `add_settings_ack`, `add_ping_ack`, `add_rst_stream`, `add_goaway`, and `add_window_update`.

## 2. Grounding in Codebase
- [`include/slabflux/transport/http_producer.hpp`](../../../include/slabflux/transport/http_producer.hpp):
  - `class http_producer`: `reset`, `bytes_written`, `view`, `start_request`, `start_response`, `add_header`, `add_content_length`, `add_keep_alive`, `add_chunked_encoding`, `end_headers`, `append_body`, `append_chunk`, `end_chunked_stream`.
  - `class http2_producer`: `reset`, `bytes_written`, `view`, `begin_headers`, `add_status`, `add_header`, `end_headers`, `add_data`, `add_settings_ack`, `add_ping_ack`, `add_rst_stream`, `add_goaway`, `add_window_update`.

## 3. References
1. **Ousterhout, J. K.** (1999). *Why Threads Are A Bad Idea (for most purposes)*. USENIX. (Avoiding heap/lock contention on I/O paths).
2. **Lemire, D.** (2021). *Number Parsing at a Gigabyte per Second*. Software: Practice and Experience. (Locale-independent `std::to_chars` formatting).
