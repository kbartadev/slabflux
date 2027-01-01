# SlabFlux I/O: Structural Parser (`slabflux/io/structural_parser.hpp`)

> **Header status:** No `slabflux/io/structural_parser.hpp` header is currently present in `include/`; see [`slabflux/io/header_parser.hpp`](../../../include/slabflux/io/header_parser.hpp), [`slabflux/io/simd_parser.hpp`](../../../include/slabflux/io/simd_parser.hpp), and `slabflux/transport/` parsers.

## Background & Purpose
- **Why It Exists (The Problem):** Standard C++ text and protocol parsers (such as `std::istringstream`, `std::string`-allocating tokenizers, or byte-by-byte scalar loops) allocate heap memory per header, copy payload bytes into owning containers, and suffer frequent branch mispredictions on delimiter scans. Conversely, naive AVX-512 implementations can trigger CPU frequency-scaling penalties on mixed workloads.
- **What It Is For & Where It Fits:** `header_parser` and `parse_frame` provide SlabFlux's zero-allocation, non-destructive ingress parsing layer. Sitting directly downstream of packet or UMEM ingress buffers, `parse_frame` extracts L2/L3/L4 metadata in O(1) via fixed-offset reads, and `header_parser::parse_fast` scans `\n`-delimited `Name: Value` headers using 256-bit AVX2 instructions, emitting `std::string_view` slices directly into the caller's underlying buffer for downstream protocol handlers.

## 1. Architectural Overview
[`slabflux/io/header_parser.hpp`](../../../include/slabflux/io/header_parser.hpp) (in `namespace slabflux::io`) provides zero-allocation, non-destructive protocol and header parsing for inbound network payloads:
- **HTTP/Text Header Scanning (`header_parser`)**: Uses 256-bit AVX2 SIMD instructions to scan `\n`-delimited `Name: Value` header lines and locate the header-body boundary without dynamic allocation or buffer mutation.
- **L2/L3/L4 Frame Extraction (`parse_frame`)**: Performs O(1) fixed-offset register reads to extract Ethernet/IPv4/UDP metadata (`src_ip`, `src_port`, `payload_len`).

All views (`std::string_view`) emitted by `header_parser` point directly into the caller's underlying packet/UMEM buffer.

## 2. Data Structures, Memory Layout & Alignment
All types reside inside `class header_parser` in `namespace slabflux::io`:

- **`static constexpr uint32_t MAX_HEADERS = 32`**: Maximum number of headers recorded per `parsed_event`.
- **`struct header_parser::net_meta`**:
  - `uint32_t src_ip` — Raw 32-bit IPv4 source address (offset 26 from Ethernet frame start).
  - `uint16_t src_port` — Raw 16-bit UDP source port (offset 34).
  - `uint16_t payload_len` — Raw 16-bit UDP length field (offset 38).
- **`struct header_parser::header_view`**:
  - `std::string_view name` — Non-owning view of the header name.
  - `std::string_view value` — Non-owning view of the header value (trimmed of leading OWS and trailing `\r`).
- **`struct header_parser::parsed_event`**:
  - `uint32_t header_count{ 0 }` — Number of populated entries in `headers`.
  - `header_view headers[MAX_HEADERS]` — Fixed-capacity array of up to 32 parsed header views.
  - `std::string_view body` — Non-owning view of the payload following the blank line terminator.

## 3. Algorithms, Concurrency & Invariants
- **AVX2 Vectorized Header Scan (`header_parser::parse_fast`)**:
  - Annotated with `SLAB_HOT` and `noexcept`. Deliberately uses AVX2 (`__m256i`, `_mm256_loadu_si256`, `_mm256_cmpeq_epi8`, `_mm256_movemask_epi8`) rather than AVX-512 to avoid AVX-512 frequency-scaling penalties.
  - Loops while `ptr < end && ev->header_count < MAX_HEADERS`.
  - **Vector path (`ptr + 32 <= end`)**:
    1. Loads 32 bytes unaligned and computes `nl_mask` for `'\n'`.
    2. If `nl_mask != 0` (`SL_EXPECT_TRUE`), finds the first newline index via `slabflux::hw::tzcnt_32(nl_mask)` and sets `nl = ptr + nl_idx`.
    3. If `nl == line_start` or `(nl == line_start + 1 && *line_start == '\r')` (empty line), sets `ev->body` to `[nl + 1, end)` and returns immediately.
    4. Computes `cl_mask` for `':'` and masks off bits at or after `nl_idx` (`cl_mask & ((1U << nl_idx) - 1)`) to prevent cross-line bleeding. Uses `slabflux::hw::tzcnt_32(line_cl_mask)` if non-zero, otherwise falls back to `std::memchr(line_start, ':', nl - line_start)` for multi-chunk header names.
    5. Skips RFC 9110 leading OWS (`' '` or `'\t'`) after `':'`, strips an optional trailing `'\r'` before `'\n'`, and records `{name, value}` in `ev->headers[ev->header_count++]`.
    6. Advances `line_start = nl + 1; ptr = line_start;`.
    7. If `nl_mask == 0`, advances `ptr += 32`.
  - **Scalar tail (`ptr + 32 > end`)**: Uses `std::memchr` for `'\n'` and `':'` with identical empty-line termination, OWS skipping, and `\r` stripping. If no `'\n'` is found, the loop breaks.
- **Physical Protocol Mapping (`parse_frame`)**:
  - Reads `eth_type` at `packet + 12` and checks against `ETH_TYPE_IPV4 = 0x0008` (big-endian `0x0800` in little-endian load). Returns zero-initialized `net_meta{}` on mismatch (`SL_EXPECT_FALSE`).
  - Reads `src_ip` at `packet + 26` and `ip_proto` at `packet + 23`.
  - If `ip_proto == PROTOCOL_UDP` (`17`, `SL_EXPECT_TRUE`), reads `src_port` at `packet + 34` and `payload_len` at `packet + 38`.
- **Concurrency & Safety**: Both functions are stateless, thread-safe for concurrent calls on disjoint buffers, and `noexcept`. `parse_frame` assumes `packet` points to at least 40 readable bytes of an Ethernet+IPv4(+UDP) frame.

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    class header_parser {
    public:
        static constexpr uint32_t MAX_HEADERS = 32;
        struct net_meta { uint32_t src_ip; uint16_t src_port; uint16_t payload_len; };
        struct header_view { std::string_view name; std::string_view value; };
        struct parsed_event {
            uint32_t header_count{ 0 };
            header_view headers[MAX_HEADERS];
            std::string_view body;
        };

        SLAB_HOT static void parse_fast(const char* ptr, const char* end, parsed_event* ev) noexcept;
    };

    static inline header_parser::net_meta parse_frame(const char* packet) noexcept;
}
```

## 5. Internal Dependencies
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp) (`slabflux::hw::tzcnt_32`)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) (`SLAB_HOT`, `SL_EXPECT_TRUE`, `SL_EXPECT_FALSE`)
