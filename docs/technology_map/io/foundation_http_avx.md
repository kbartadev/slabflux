# Foundation: http_avx.hpp

**Header:** [`include/slabflux/transport/http_avx.hpp`](../../../include/slabflux/transport/http_avx.hpp)

## 1. Theoretical & Hardware Foundation

`http_avx.hpp` implements a zero-copy, SIMD-accelerated HTTP/1.1 request parser (`http_avx_parser`) that populates an `http_request_event` with `std::string_view` slices into the raw ingress buffer:

- **Tiered SIMD Delimiter Search (`find_char`, `find_two_chars`):** Scans input buffers using compile-time selected vector widths: 64-byte AVX-512BW (`_mm512_loadu_si512`, `_mm512_cmpeq_epi8_mask`, `__builtin_ctzll`), 32-byte AVX2 (`_mm256_loadu_si256`, `_mm256_cmpeq_epi8`, `_mm256_testz_si256`, `_mm256_movemask_epi8`, `__builtin_ctz`), 16-byte SSE (`_mm_loadu_si128`, `_mm_cmpeq_epi8`, `_mm_testz_si128`, `_mm_movemask_epi8`), and scalar tail loops. Trailing unaligned bytes are handled via overlapping tail loads (`len - 64`, `len - 32`, `len - 16`).
- **Branchless Case-Insensitive Matching (`ieq`, `icontains`):** `ieq` lowercases ASCII letters branchlessly (`ca |= (static_cast<unsigned int>(ca - 'A') <= 25) ? 0x20 : 0`), while `icontains` scans for either case variant of the first needle character in 64-byte (AVX-512BW) or 32-byte (AVX2) chunks before verifying the full substring with `ieq`.
- **Header Validation & Framing Safety:** Enforces header key lengths in `[1, 64]`, validates visible ASCII key bytes `[33, 126]` in SIMD (AVX-512BW / AVX2 / SSE) and scalar paths, rejects `CR`/`LF` inside header values, trims OWS (`' '`, `'\t'`), parses `Content-Length` via `std::from_chars`, tracks `Connection` (`close` / `keep-alive`), and rejects `Transfer-Encoding: chunked`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/transport/http_avx.hpp`](../../../include/slabflux/transport/http_avx.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::transport`):**
  - `struct http_avx_parser`:
    - `static bool ieq(std::string_view a, std::string_view b) noexcept`
    - `static bool icontains(std::string_view hay, std::string_view needle) noexcept`
    - `static size_t find_char(const char* ptr, size_t len, char c1) noexcept`
    - `static size_t find_two_chars(const char* ptr, size_t len, char c1, char c2, char& out_c) noexcept`
    - `template<typename T> bool on(T& req) const noexcept`: pipeline stage hook forwarding to `parse(req.raw_buffer, req.buffer_length, req)`.
    - `static bool parse(const char* raw_buffer, size_t length, http_request_event& out_event) noexcept`

## 3. References

1. **Fielding, R., Nottingham, M., & Reschke, J.** (2022). *HTTP/1.1 (RFC 9112)*. IETF.
2. **Intel Corporation.** *Intel Intrinsics Guide* (AVX-512BW, AVX2, SSE).
