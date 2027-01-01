# Foundation: http_avx.hpp

**Header:** [`include/slabflux/transport/http_avx.hpp`](../../../include/slabflux/transport/http_avx.hpp)

## 1. Theoretical & Hardware Foundation

Parsing HTTP/1.1 request lines and headers byte-by-byte introduces branch mispredictions on delimiter scanning (`' '`, `':'`, `'\n'`) and character-class validation. Data-parallel SIMD instructions allow scanning 16, 32, or 64 bytes per cycle:
- **Vectorized Delimiter Search**: Broadcasting target delimiter bytes (`_mm512_set1_epi8`, `_mm256_set1_epi8`, `_mm_set1_epi8`) and comparing against unaligned input loads produces a bitmask of matching byte positions (`_mm512_cmpeq_epi8_mask` on AVX-512BW, `_mm256_movemask_epi8` on AVX2, `_mm_movemask_epi8` on 16-byte SSE). The first match offset is extracted in constant time via count-trailing-zeros (`__builtin_ctzll` / `__builtin_ctz`). Overlapping tail loads handle inputs shorter than a full vector stride without scalar fallback when length meets the minimum vector width.
- **SIMD Token Character Validation**: Header field names are validated against the printable ASCII range `[33, 126]` in parallel using signed byte range comparisons (`_mm512_cmplt_epi8_mask` / `_mm512_cmpgt_epi8_mask` or `_mm256_cmpgt_epi8` / `_mm_cmpgt_epi8`).
- **Branchless Case-Insensitive Matching**: ASCII case folding (`ca |= (static_cast<unsigned int>(ca - 'A') <= 25) ? 0x20 : 0`) avoids lookup tables and unpredictable branches during header name and value matching.
- **Zero-Copy Framing**: Parsed fields (`method`, `uri`, `headers`, `body`) are stored as `std::string_view` slices directly into the caller's `raw_buffer`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/transport/http_avx.hpp`](../../../include/slabflux/transport/http_avx.hpp)
- **Verified Symbols & Invariants (`struct slabflux::transport::http_avx_parser`):**
  - `static SLAB_FORCE_INLINE bool ieq(std::string_view a, std::string_view b) noexcept`: Branchless ASCII case-insensitive string equality.
  - `static SLAB_FORCE_INLINE bool icontains(std::string_view hay, std::string_view needle) noexcept`: Case-insensitive substring search using AVX-512BW (`__AVX512F__ && __AVX512BW__`), AVX2 (`__AVX2__`), and scalar tail fallback.
  - `SLAB_FORCE_INLINE static size_t find_char(const char* ptr, size_t len, char c1) noexcept`: Delimiter search supporting 64-byte AVX-512BW, 32-byte AVX2, 16-byte `__m128i`, and scalar paths.
  - `SLAB_FORCE_INLINE static size_t find_two_chars(const char* ptr, size_t len, char c1, char c2, char& out_c) noexcept`: Dual-delimiter search across AVX-512BW, AVX2, 16-byte `__m128i`, and scalar paths.
  - `template<typename T> SLAB_FORCE_INLINE bool on(T& req) const noexcept`: Pipeline hook delegating to `parse(req.raw_buffer, req.buffer_length, req)`.
  - `static bool parse(const char* raw_buffer, size_t length, http_request_event& out_event) noexcept`: Parses HTTP/1.1 method, URI, version, and headers (`key_len` in `1..64`, bounded by `http_request_event::MAX_HEADERS`, printable ASCII `[33, 126]` check, OWS trimming, `Content-Length` via `std::from_chars`, `Connection` `close`/`keep-alive`, rejects `Transfer-Encoding` containing `chunked`), and sets `out_event.body` and `out_event.bytes_consumed`.

## 3. References

1. Fielding, R., et al. "HTTP/1.1 Message Syntax and Routing", RFC 9112, 2022.
2. Intel Corporation. "Intel® Intrinsics Guide" (AVX2 `_mm256_cmpeq_epi8`, `_mm256_movemask_epi8`).
