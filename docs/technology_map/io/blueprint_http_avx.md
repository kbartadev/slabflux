# Blueprint: http_avx.hpp

**Header:** [`include/slabflux/transport/http_avx.hpp`](../../../include/slabflux/transport/http_avx.hpp)

## 1. Architectural Role

`http_avx_parser` is a zero-allocation, SIMD-accelerated HTTP/1.1 request parser in the transport layer. It parses request lines, headers, and bodies into `http_request_event` using AVX-512BW, AVX2, and SSE intrinsics with scalar tail fallbacks.

## 2. Core Components & API Quick-Reference

- **Namespace:** `slabflux::transport`
- **Struct:** `http_avx_parser`
  - **SIMD String & Delimiter Helpers:**
    - `static SLAB_FORCE_INLINE bool ieq(std::string_view a, std::string_view b) noexcept`: branchless ASCII case-insensitive equality.
    - `static SLAB_FORCE_INLINE bool icontains(std::string_view hay, std::string_view needle) noexcept`: case-insensitive substring search using AVX-512BW (`__AVX512F__ && __AVX512BW__`), AVX2 (`__AVX2__`), or scalar fallback.
    - `SLAB_FORCE_INLINE static size_t find_char(const char* ptr, size_t len, char c1) noexcept`: vectorized single-character scan (64B AVX-512BW, 32B AVX2, 16B SSE, scalar tail).
    - `SLAB_FORCE_INLINE static size_t find_two_chars(const char* ptr, size_t len, char c1, char c2, char& out_c) noexcept`: vectorized two-delimiter scan returning the index and matched character in `out_c`.
  - **Parsing & Pipeline Hooks:**
    - `static bool parse(const char* raw_buffer, size_t length, http_request_event& out_event) noexcept`: parses method, URI, version, headers, and body.
    - `template<typename T> SLAB_FORCE_INLINE bool on(T& req) const noexcept`: pipeline stage adapter invoking `parse(req.raw_buffer, req.buffer_length, req)`.

## 3. Integration & Constraints

- **Validation Rules in `parse`:**
  - Header keys must be `1..64` bytes of printable ASCII (`[33, 126]`), validated via SIMD (`AVX-512BW` / `AVX2` / `SSE`) or scalar loop; total headers cannot exceed `http_request_event::MAX_HEADERS`.
  - Header values are trimmed of leading/trailing OWS (`' '`, `'\t'`) and trailing `'\r'`, and reject embedded `'\r'` or `'\n'`.
  - Interprets `Content-Length` (via `std::from_chars`), `Connection` (`close` / `keep-alive`), and rejects `Transfer-Encoding: chunked`.
  - Fails if `out_event.content_length > available_body` (after stripping an optional trailing `'\0'`).
- **View Lifetime:** `out_event` fields (`method`, `uri`, `headers[i].key`, `headers[i].value`, `body`) are `std::string_view`s pointing into `raw_buffer`.
- **Related Files:**
  - Header: [`include/slabflux/transport/http_avx.hpp`](../../../include/slabflux/transport/http_avx.hpp)
  - Foundation: [`foundation_http_avx.md`](foundation_http_avx.md)
