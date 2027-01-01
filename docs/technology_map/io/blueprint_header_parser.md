# Blueprint: header_parser.hpp

**Header:** [`include/slabflux/io/header_parser.hpp`](../../../include/slabflux/io/header_parser.hpp)

## 1. Architectural Role

`header_parser.hpp` provides zero-allocation, SIMD-accelerated text header parsing (`header_parser::parse_fast`) and direct byte-offset Ethernet/IPv4/UDP metadata extraction (`parse_frame`) for ingress packet buffers.

## 2. Core Components & API Quick-Reference

- **Namespace:** `slabflux::io`
- **Class:** `header_parser`
  - `static constexpr uint32_t MAX_HEADERS = 32;`
  - `struct net_meta { uint32_t src_ip; uint16_t src_port; uint16_t payload_len; };`
  - `struct header_view { std::string_view name; std::string_view value; };`
  - `struct parsed_event { uint32_t header_count{0}; header_view headers[MAX_HEADERS]; std::string_view body; };`
  - `SLAB_HOT static void parse_fast(const char* ptr, const char* end, parsed_event* ev) noexcept`:
    - Scans `[ptr, end)` in 32-byte AVX2 chunks (`_mm256_loadu_si256`, `_mm256_cmpeq_epi8`, `_mm256_movemask_epi8`, `slabflux::hw::tzcnt_32`) for `\n` and `:` delimiters, falling back to `std::memchr` for the tail (<32 bytes) or multi-chunk header names.
    - Trims leading RFC 9110 OWS (`' '` and `'\t'`) and trailing `'\r'` from header values.
    - Stops at an empty line (`\n` or `\r\n`) and sets `ev->body` to the remaining slice, or when `ev->header_count == MAX_HEADERS`.
- **Free Function:**
  - `static inline header_parser::net_meta parse_frame(const char* packet) noexcept`:
    - Reads 16-bit EtherType at offset `12`; returns zero-initialized `net_meta` if not IPv4 (`0x0008` in little-endian load for big-endian `0x0800`).
    - Extracts `src_ip` at offset `26` and `ip_proto` at offset `23`; if `ip_proto == 17` (UDP), extracts `src_port` at offset `34` and `payload_len` at offset `38`.

## 3. Integration & Constraints

- **Lifetime:** `parsed_event::headers` and `parsed_event::body` hold `std::string_view` slices referencing `[ptr, end)`; the caller must keep the source buffer alive while `ev` is used.
- **Raw Frame Offsets:** `parse_frame` assumes an untagged Ethernet II header (14 bytes) followed by a standard 20-byte IPv4 header without IP options (UDP header starting at byte 34) and at least 40 readable bytes for UDP frames.
- **Related Files:**
  - Header: [`include/slabflux/io/header_parser.hpp`](../../../include/slabflux/io/header_parser.hpp)
  - Foundation: [`foundation_header_parser.md`](foundation_header_parser.md)
