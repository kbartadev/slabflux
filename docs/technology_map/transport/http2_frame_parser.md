# SlabFlux Transport: HTTP/2 Frame Parser ([`slabflux/transport/http2_frame_parser.hpp`](../../../include/slabflux/transport/http2_frame_parser.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** HTTP/2 multiplexes streams over a 9-octet big-endian binary frame header; generic framing libraries often allocate intermediate frame objects, copy header bytes, or perform unannotated error checks that degrade instruction-cache locality on the transport hot path.
- **What It Is For & Where It Fits:** `slabflux::transport::http2_frame_parser` provides a stateless, `noexcept`, zero-allocation `parse_header()` routine (annotated with `SLAB_HOT` and `SL_UNLIKELY`) along with RFC 7540 `http2_frame_type` and `http2_flags` definitions to decode 9-byte frame headers directly from a `std::string_view` into `http2_frame_header`. It sits at the base of SlabFlux's HTTP/2 transport layer ahead of payload and HPACK decoding.

## 1. Architectural Overview
- **Namespace**: `slabflux::transport`
- **Role in SlabFlux**: High-performance, zero-allocation HTTP/2.0 binary 9-octet frame header parser (`http2_frame_parser`) and RFC 7540 frame type/flag definitions.
- **Execution & Memory Model**: Purely stateless, zero-allocation header decoding directly from a `std::string_view` network buffer into a caller-provided `http2_frame_header` struct. Annotated with `SLAB_HOT` and `SL_UNLIKELY` branch hints for hot-path instruction layout.
- **Concurrency Model**: Stateless and `noexcept`; safe for concurrent invocation across threads.

## 2. Data Structures, Memory Layout & Alignment
- `enum class http2_frame_type : uint8_t`:
  - `DATA = 0x0`, `HEADERS = 0x1`, `PRIORITY = 0x2`, `RST_STREAM = 0x3`, `SETTINGS = 0x4`, `PUSH_PROMISE = 0x5`, `PING = 0x6`, `GOAWAY = 0x7`, `WINDOW_UPDATE = 0x8`, `CONTINUATION = 0x9`.
- `namespace http2_flags`:
  - `constexpr uint8_t ACK = 0x1`
  - `constexpr uint8_t END_STREAM = 0x1`
  - `constexpr uint8_t END_HEADERS = 0x4`
  - `constexpr uint8_t PADDED = 0x8`
  - `constexpr uint8_t PRIORITY = 0x20`
- `struct http2_frame_header`:
  - `uint32_t length`: 24-bit unsigned payload length.
  - `http2_frame_type type`: 8-bit frame type.
  - `uint8_t flags`: 8-bit frame flags bitmask.
  - `uint32_t stream_id`: 31-bit stream identifier (MSB reserved bit masked off).

## 3. Algorithms, Concurrency & Invariants
- **9-Octet Frame Header Decoding (`parse_header`)**:
  1. Checks `if (SL_UNLIKELY(buffer.size() < 9)) return false;` to guarantee safe in-bounds reads.
  2. Extracts the 24-bit big-endian payload length from bytes `0..2`: `(ptr[0] << 16) | (ptr[1] << 8) | ptr[2]`.
  3. Reads `type` from `ptr[3]` and `flags` from `ptr[4]`.
  4. Converts the 32-bit big-endian stream ID at `ptr + 5` via `core::endian::network_to_host32` and masks with `0x7FFFFFFF` to clear the reserved R bit per RFC 7540 §4.1.

## 4. Public API & Signatures
```cpp
namespace slabflux::transport {
    enum class http2_frame_type : uint8_t { ... };

    namespace http2_flags { ... }

    struct http2_frame_header {
        uint32_t length;
        http2_frame_type type;
        uint8_t flags;
        uint32_t stream_id;
    };

    class http2_frame_parser {
    public:
        SLAB_HOT static bool parse_header(std::string_view buffer, http2_frame_header& out_header) noexcept;
    };
}
```
- `parse_header(std::string_view buffer, http2_frame_header& out_header) noexcept`: Parses the 9-byte HTTP/2 frame header into `out_header`; returns `true` on success or `false` if `buffer.size() < 9`.

## 5. Internal Dependencies
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
