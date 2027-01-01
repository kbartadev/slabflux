# SlabFlux Transport: HTTP Frame ([`slabflux/transport/http_frame.hpp`](../../../include/slabflux/transport/http_frame.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Conventional HTTP request structs copy method, URI, headers, and body into owning `std::string` or associative map containers, introducing heap allocations, pointer chasing, and cache-line splits when requests cross from transport parsing to domain handlers.
- **What It Is For & Where It Fits:** `http_frame.hpp` defines the zero-copy, cache-line-aligned (`alignas(64)`) `http_frame` contract, `alignas(16)` `http_header`, and incremental `parser_state` enum in `slabflux::transport`, representing all parsed tokens as non-owning `std::string_view` slices with compile-time DoS bounds (`MAX_BODY_SIZE`, `MAX_HEADERS`, `MAX_METHOD_SIZE`, `MAX_URI_SIZE`, `MAX_HEADER_FIELD_SIZE`). It acts as the shared data contract between incremental HTTP parsers (such as `baremetal_parser` or `http2_parser`) and downstream application handlers. Use it whenever an incremental, zero-allocation HTTP request representation is required across parsing boundaries.

## 1. Architectural Overview
Namespace: `slabflux::transport`

`http_frame.hpp` defines the zero-copy, cache-line-aligned HTTP request frame contract (`http_frame`) and its resumable parser state machine (`parser_state`). All parsed request tokens (`method`, `uri`, `version`, header keys/values, and `body`) are represented as non-owning `std::string_view` slices, enabling zero-allocation promotion from transport parsing to domain logic.

## 2. Data Structures, Memory Layout & Alignment

### `enum class parser_state : uint8_t`
States for incremental/resumable HTTP parsing:
- `METHOD`, `URI`, `VERSION`
- `HEADER_KEY`, `HEADER_VAL`
- `BODY`, `CHUNK_SIZE`, `CHUNK_DATA`
- `TRAILER`
- `DONE`

### `struct alignas(16) http_header`
Verified via `static_assert(alignof(http_header) == 16)`:
- `std::string_view key`
- `std::string_view value`

### `struct alignas(64) http_frame`
Verified via `static_assert(alignof(http_frame) == 64)` to prevent cache-line splits during promotion:

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `method` | `std::string_view` | `{}` | HTTP request method |
| `uri` | `std::string_view` | `{}` | Request target URI |
| `version` | `std::string_view` | `{}` | HTTP protocol version |
| `headers` | `std::array<http_header, 32>` | `{}` | Fixed-capacity array of parsed headers |
| `header_count` | `size_t` | `0` | Number of populated entries in `headers` |
| `body` | `std::string_view` | `{}` | Non-owning view of request body |
| `is_chunked` | `bool` | `false` | True if `Transfer-Encoding: chunked` applies |
| `has_content_length` | `bool` | `false` | True if `Content-Length` was parsed |
| `content_length` | `size_t` | `0` | Declared content length in bytes |
| `accumulated_body_size` | `size_t` | `0` | Bytes accumulated so far across body/chunks |
| `total_bytes_consumed` | `size_t` | `0` | Total input bytes consumed for this frame |
| `internal_state` | `parser_state` | `parser_state::METHOD` | Current resumable parser state |
| `consumed_in_state` | `size_t` | `0` | Bytes consumed within the current `internal_state` |

## 3. Constants & Invariants
`http_frame` defines compile-time DoS and token-scanning bounds:
- `MAX_BODY_SIZE = 16 * 1024 * 1024` (16 MiB)
- `MAX_HEADERS = 32`
- `MAX_METHOD_SIZE = 16`
- `MAX_URI_SIZE = 2048`
- `MAX_HEADER_FIELD_SIZE = 4096`

`reset()` clears all `std::string_view` fields, resets all counters and flags to `0`/`false`, and restores `internal_state = parser_state::METHOD`.

## 4. Public API & Signatures

```cpp
namespace slabflux::transport {

    enum class parser_state : uint8_t {
        METHOD, URI, VERSION,
        HEADER_KEY, HEADER_VAL,
        BODY, CHUNK_SIZE, CHUNK_DATA,
        TRAILER,
        DONE
    };

    struct alignas(16) http_header {
        std::string_view key;
        std::string_view value;
    };

    struct alignas(64) http_frame {
        // ... fields ...
        void reset() noexcept;

        static constexpr size_t MAX_BODY_SIZE = 16 * 1024 * 1024;
        static constexpr size_t MAX_HEADERS = 32;
        static constexpr size_t MAX_METHOD_SIZE = 16;
        static constexpr size_t MAX_URI_SIZE = 2048;
        static constexpr size_t MAX_HEADER_FIELD_SIZE = 4096;
    };

}
```

## 5. Internal Dependencies
None. (`http_frame.hpp` depends only on standard library headers and `<immintrin.h>`.)
