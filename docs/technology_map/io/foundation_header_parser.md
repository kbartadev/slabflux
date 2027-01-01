# Foundation: header_parser.hpp

**Header:** [`include/slabflux/io/header_parser.hpp`](../../../include/slabflux/io/header_parser.hpp)

## 1. Theoretical & Hardware Foundation

`header_parser.hpp` provides zero-copy header scanning and L2/L3/L4 frame metadata extraction designed to avoid AVX-512 frequency-scaling penalties and per-byte branching:

- **AVX2 32-Byte Parallel Delimiter Scanning:** `header_parser::parse_fast` loads 32-byte unaligned chunks (`_mm256_loadu_si256`) and compares against `'\n'` and `':'` in parallel (`_mm256_cmpeq_epi8`, `_mm256_movemask_epi8`). The first newline index is extracted with `slabflux::hw::tzcnt_32(nl_mask)`, and colons on the same line are isolated by masking out bits at or after `nl_idx` (`cl_mask & ((1U << nl_idx) - 1)`).
- **Zero-Copy View Construction & Scalar Tail:** Header names, values, and message bodies are emitted as `std::string_view` slices directly into the input buffer, trimming leading OWS (`' '`, `'\t'`) and trailing `'\r'`. Multi-chunk header names and `< 32`-byte buffer tails fall back to `std::memchr`.
- **Direct Offset Protocol Extraction:** `parse_frame` extracts Ethernet EtherType (offset 12, `ETH_TYPE_IPV4 = 0x0008`), IPv4 protocol (offset 23, `PROTOCOL_UDP = 17`), IPv4 source address (offset 26), UDP source port (offset 34), and UDP length (offset 38) via fixed-offset pointer loads without intermediate struct copies.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/header_parser.hpp`](../../../include/slabflux/io/header_parser.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::io`):**
  - `class header_parser`:
    - `static constexpr uint32_t MAX_HEADERS = 32`
    - `struct net_meta { uint32_t src_ip; uint16_t src_port; uint16_t payload_len; }`
    - `struct header_view { std::string_view name; std::string_view value; }`
    - `struct parsed_event { uint32_t header_count{ 0 }; header_view headers[MAX_HEADERS]; std::string_view body; }`
    - `static void parse_fast(const char* ptr, const char* end, parsed_event* ev) noexcept`
  - `static inline header_parser::net_meta parse_frame(const char* packet) noexcept`

## 3. References

1. **Patterson, D. A., & Hennessy, J. L.** (2017). *Computer Organization and Design*.
2. **Intel Corporation.** *Intel 64 and IA-32 Architectures Optimization Reference Manual*.
