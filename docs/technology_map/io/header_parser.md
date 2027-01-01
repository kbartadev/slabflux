# SlabFlux I/O: Header Parser ([`slabflux/io/header_parser.hpp`](../../../include/slabflux/io/header_parser.hpp))

## 1. Architectural Overview
Standard library or stream-based packet and header parsers allocate `std::string`s, copy payloads, and branch on every byte, causing heap allocation jitter and branch-misprediction stalls on high-rate ingress paths. `slabflux::io::header_parser` replaces those paths with a stateless, zero-allocation ingress parsing gate in `slabflux::io` that extracts Ethernet/IPv4/UDP metadata (`parse_frame`) and AVX2-scans `Name: Value` headers (`parse_fast`) into non-owning `std::string_view` slices (`parsed_event`) pointing directly into the caller-owned DMA or socket buffer. Upstream DPDK or socket ingress handlers pass raw buffer pointers into it before dispatching parsed events downstream.

- **Execution & Memory Model**: Purely static, stateless parsing routines (`SLAB_HOT`). Uses AVX2 256-bit SIMD scans (avoiding AVX-512 frequency scaling penalties) with scalar fallbacks for tail bytes and multi-chunk headers.

## 2. Data Structures, Memory Layout & Alignment
- **`class header_parser`**:
  - `static constexpr uint32_t MAX_HEADERS = 32`
  - **`struct net_meta`**:
    - `uint32_t src_ip` — Raw 32-bit source IPv4 address (network byte order as loaded from packet offset 26).
    - `uint16_t src_port` — Raw 16-bit UDP source port (offset 34).
    - `uint16_t payload_len` — Raw 16-bit UDP length field (offset 38).
  - **`struct header_view`**:
    - `std::string_view name`
    - `std::string_view value`
  - **`struct parsed_event`**:
    - `uint32_t header_count{0}`
    - `header_view headers[MAX_HEADERS]`
    - `std::string_view body`

## 3. Algorithms, Concurrency & Invariants
- **AVX2 Header Scanning (`header_parser::parse_fast`)**:
  - Broadcasts `'\n'`, `':'`, `' '`, and `'\t'` into `__m256i` registers.
  - While `ptr + 32 <= end` and `ev->header_count < MAX_HEADERS`:
    1. Loads 32 bytes via `_mm256_loadu_si256` and builds a newline bitmask (`_mm256_movemask_epi8(_mm256_cmpeq_epi8(chunk, v_newline))`).
    2. When `nl_mask != 0` (predicted `SL_EXPECT_TRUE`), locates the first `'\n'` with `slabflux::hw::tzcnt_32(nl_mask)`.
    3. Empty-line termination: if `nl == line_start` or `(nl == line_start + 1 && *line_start == '\r')`, sets `ev->body` to `[nl + 1, end)` and returns immediately.
    4. Colon detection: computes `cl_mask` across the same 32-byte register and masks out bits at or after `nl_idx` (`cl_mask & ((1U << nl_idx) - 1)`) to prevent cross-line bleeding. Uses `tzcnt_32(line_cl_mask)` if non-zero, falling back to `std::memchr(line_start, ':', nl - line_start)` for headers spanning multiple 32-byte chunks.
    5. RFC 9110 OWS trimming: advances `val_start` past leading `' '` and `'\t'` characters and strips a trailing `'\r'` before recording `{name, value}` in `ev->headers[ev->header_count++]`.
    6. Advances `line_start = ptr = nl + 1`.
  - **Scalar Tail Fallback**: When fewer than 32 bytes remain (`ptr + 32 > end`), uses `std::memchr` for `'\n'` and `':'` with identical empty-line termination, OWS stripping, and `\r` trimming.
  - **Invariants**: Assumes `ev` is pre-initialized (`header_count == 0` if reusing) and the underlying `[ptr, end)` buffer outlives `ev` since `string_view`s are non-owning. Stops if `ev->header_count == MAX_HEADERS` or no further `'\n'` is found.
- **O(1) Ethernet/IPv4/UDP Extraction (`parse_frame`)**:
  - Reads Ethernet EtherType at byte offset `12` and compares against `ETH_TYPE_IPV4 = 0x0008` (little-endian representation of big-endian `0x0800`). Returns zero-initialized `net_meta` if not IPv4.
  - Reads `src_ip` at offset `26` and `ip_proto` at offset `23`.
  - If `ip_proto == PROTOCOL_UDP` (`17`), extracts `src_port` at offset `34` and `payload_len` at offset `38`.
  - **Invariants**: Assumes a standard 14-byte Ethernet header + 20-byte IPv4 header without VLAN tags or IP options, and a buffer of at least 40 readable bytes.

## 4. Public API & Signatures
- `class header_parser`
  - `static constexpr uint32_t MAX_HEADERS = 32`
  - `struct net_meta`, `struct header_view`, `struct parsed_event`
  - `SLAB_HOT static void parse_fast(const char* ptr, const char* end, parsed_event* ev) noexcept` — Parses HTTP-style `Name: Value` headers and body slice into `ev`.
- Free function in `slabflux::io`:
  - `static inline header_parser::net_meta parse_frame(const char* packet) noexcept` — Extracts `src_ip`, `src_port`, and `payload_len` from a raw Ethernet/IPv4/UDP frame.

## 5. Internal Dependencies
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
