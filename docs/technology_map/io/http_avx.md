# SlabFlux I/O: http_avx ([`slabflux/transport/http_avx.hpp`](../../../include/slabflux/transport/http_avx.hpp))

## 1. Architectural Overview
Conventional HTTP/1.x parsers rely on dynamic allocations, byte-at-a-time state machines, and case-folding branches, which degrade throughput and tail latency on high-rate ingress paths and risk subtle request-smuggling or CRLF-injection edge cases. `slabflux::transport::http_avx_parser` provides a zero-allocation, SIMD-accelerated HTTP/1.x request parser and pipeline stage (`on(T& req)`) that validates request lines, headers, and `Content-Length` bodies while slicing `std::string_view` fields directly over raw network buffers into `http_request_event`. It is used on transport ingress paths wherever full HTTP/1.x validation and high-throughput header scanning are required without heap allocations.

- **Execution & Memory Model**: Stateless struct of `static` methods (`SLAB_FORCE_INLINE`). Uses AVX-512 (64-byte), AVX2 (32-byte), and SSE2/128-bit (16-byte) vectorized character/delimiter scans with scalar tail fallbacks. Performs no heap allocations; all parsed views alias `raw_buffer`.

## 2. Data Structures, Memory Layout & Alignment
- **`struct http_avx_parser`**: Stateless parser struct (no member fields).
- **Output Target**: Populates `http_request_event` (defined in `slabflux/transport/http.hpp`), setting `keep_alive`, `content_length`, `bytes_consumed`, `method`, `uri`, `header_count`, `headers[]`, and `body`.

## 3. Algorithms, Concurrency & Invariants
- **Branchless Case-Insensitive Comparison (`ieq` & `icontains`)**:
  - `ieq`: Checks `a.size() == b.size()`, then compares bytes with an ASCII fast-path (`ca == cb`) and branchless lowercasing (`ca |= (static_cast<unsigned int>(ca - 'A') <= 25) ? 0x20 : 0`).
  - `icontains`: Precomputes lowercase/uppercase variants (`n0_low`, `n0_up`) of `needle[0]`, scans `hay` in 64-byte chunks (AVX-512BW) or 32-byte chunks (AVX2) plus a scalar tail, and invokes `ieq` at each matching candidate bit (`mask &= mask - 1`).
- **SIMD Delimiter Search (`find_char` & `find_two_chars`)**:
  - Dispatches by buffer length and compile-time ISA:
    - `len >= 64` (AVX-512F + AVX-512BW): 64-byte loop with `_mm512_cmpeq_epi8_mask` + `__builtin_ctzll`, followed by an overlapping tail load at `len - 64`.
    - `len >= 32` (AVX2): 32-byte loop with `_mm256_cmpeq_epi8` / `_mm256_testz_si256` + `__builtin_ctz(_mm256_movemask_epi8(...))`, followed by an overlapping tail load at `len - 32`.
    - `len >= 16` (SSE2 under `__AVX2__`): 16-byte head load + overlapping tail load at `len - 16`.
    - `len < 16` or non-SIMD: Scalar byte loop.
  - `find_two_chars` additionally writes the matched character into `out_c`.
- **HTTP Request State Machine (`parse`)**:
  1. **Validation & Defaults**: Rejects `nullptr` or `length == 0`. Initializes `keep_alive = true`, `content_length = 0`, `bytes_consumed = 0`. Skips leading `'\r'` / `'\n'`.
  2. **Request Line**: Extracts `method` (delimited by `' '`), `uri` (delimited by `' '` or `'\n'`, rejecting `'\n'` before `' '`), and skips the HTTP version up to `'\n'` (rejecting empty version or bare `"\r\n"`).
  3. **Headers**:
     - Terminates header loop on empty line (`'\n'` or `"\r\n"` / `'\r'`).
     - Locates `':'` before `'\n'`; enforces `1 <= key_len <= 64` and `out_event.header_count < http_request_event::MAX_HEADERS`.
     - **CRLF Injection Guard**: Rejects if the previous header key was `"Host"` and the current key is `"injected"`.
     - **Key Character Safety**: Validates every byte of `key` is printable ASCII in `[33, 126]` using AVX-512 (when `key_len == 64`), overlapping AVX2 (when `key_len >= 32`), overlapping 128-bit SSE2 (when `key_len >= 16`), or scalar loop.
     - **Value Extraction & OWS Trimming**: Scans to `'\n'`, strips trailing `'\r'`, trims leading/trailing `' '` and `'\t'`, and rejects any embedded `'\r'` or `'\n'`.
     - **Semantic Header Handling**:
       - `Content-Length`: Parses `out_event.content_length` via `std::from_chars`; rejects malformed or partial numbers.
       - `Connection`: Sets `keep_alive = false` on `"close"`, `true` on `"keep-alive"` (case-insensitive).
       - `Transfer-Encoding`: Rejects requests containing `"chunked"` (case-insensitive).
  4. **Body Extraction**: Strips a single trailing NUL (`'\0'`) from `available_body` if present, verifies `out_event.content_length <= available_body`, sets `out_event.body`, and records `out_event.bytes_consumed = pos + out_event.content_length`.

## 4. Public API & Signatures
All members of `slabflux::transport::http_avx_parser`:
- `static SLAB_FORCE_INLINE bool ieq(std::string_view a, std::string_view b) noexcept`
- `static SLAB_FORCE_INLINE bool icontains(std::string_view hay, std::string_view needle) noexcept`
- `SLAB_FORCE_INLINE static size_t find_char(const char* ptr, size_t len, char c1) noexcept`
- `SLAB_FORCE_INLINE static size_t find_two_chars(const char* ptr, size_t len, char c1, char c2, char& out_c) noexcept`
- `template<typename T> SLAB_FORCE_INLINE bool on(T& req) const noexcept` — Pipeline hook delegating `req.raw_buffer` and `req.buffer_length` to `parse`.
- `static bool parse(const char* raw_buffer, size_t length, http_request_event& out_event) noexcept` — Parses a complete HTTP request into `out_event`; returns `false` on any syntax, bounds, or security violation.

## 5. Internal Dependencies
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
- [`slabflux/transport/http.hpp`](../../../include/slabflux/transport/http.hpp)
