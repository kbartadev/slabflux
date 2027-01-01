# Blueprint: http_avx.hpp

**Header:** [`include/slabflux/transport/http_avx.hpp`](../../../include/slabflux/transport/http_avx.hpp)

## 1. Architectural Role
`http_avx_parser` is a zero-allocation, zero-copy HTTP/1.1 request parser in `slabflux::transport`. It scans raw network buffers using AVX-512BW, AVX2, and SSE2 intrinsics (with scalar tail fallbacks) to populate an `http_request_event` with `std::string_view` slices directly into the caller's buffer.

## 2. Core Components & API Quick-Reference
Defined in `struct slabflux::transport::http_avx_parser`:

- **`static SLAB_FORCE_INLINE bool ieq(std::string_view a, std::string_view b) noexcept`**
  Branchless ASCII case-insensitive string equality.
- **`static SLAB_FORCE_INLINE bool icontains(std::string_view hay, std::string_view needle) noexcept`**
  Case-insensitive substring search using AVX-512BW (64-byte), AVX2 (32-byte), and scalar tail scanning with `__builtin_ctzll` / `__builtin_ctz`.
- **`SLAB_FORCE_INLINE static size_t find_char(const char* ptr, size_t len, char c1) noexcept`**
  SIMD single-character search (64B AVX-512BW, 32B AVX2, 16B SSE2, scalar fallback). Returns `std::string_view::npos` if not found.
- **`SLAB_FORCE_INLINE static size_t find_two_chars(const char* ptr, size_t len, char c1, char c2, char& out_c) noexcept`**
  SIMD dual-delimiter search; writes the matched character to `out_c` and returns its offset.
- **`template<typename T> SLAB_FORCE_INLINE bool on(T& req) const noexcept`**
  Pipeline stage hook that invokes `parse(req.raw_buffer, req.buffer_length, req)`.
- **`static bool parse(const char* raw_buffer, size_t length, http_request_event& out_event) noexcept`**
  Parses request line (`method`, `uri`, version), headers, and `body` into `out_event` (defined in [`http.hpp`](../../../include/slabflux/transport/http.hpp)).

## 3. Integration & Constraints
- **Header & character limits**:
  - Maximum headers: `http_request_event::MAX_HEADERS` (`16`).
  - Header key length must be `1..64` bytes, with every byte in printable ASCII `[33, 126]`.
  - Rejects `Transfer-Encoding: chunked` (returns `false`) and any `Content-Length` exceeding available body bytes or failing `std::from_chars`.
  - Trims optional whitespace (`' '`, `'\t'`) around header values and rejects embedded `\r` or `\n`.
- **Lifetime**: `out_event` fields (`method`, `uri`, `headers`, `body`) are `std::string_view`s pointing into `raw_buffer`; the caller must keep `raw_buffer` valid while `out_event` is in use.
- **Related headers**:
  - [`include/slabflux/transport/http_avx.hpp`](../../../include/slabflux/transport/http_avx.hpp)
  - [`include/slabflux/transport/http.hpp`](../../../include/slabflux/transport/http.hpp)
