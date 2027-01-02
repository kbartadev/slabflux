# SlabFlux Transport: Stateful Baremetal Parser ([`baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp))

## 1. Architectural Overview
Namespace: `slabflux::transport`

Single-shot HTTP parsers fail or require full-buffer re-scanning when TCP streams arrive fragmented (including byte-at-a-time Slowloris traffic or chunked transfers), while conventional `switch`-based state machines suffer branch-predictor thrashing and heap-backed header allocations.

`slabflux::transport::baremetal_parser` is a stateful, resumable HTTP/1.x DFA parser using computed-goto dispatch, AVX2/AVX-512 delimiter scanning (`slabflux/hw/intrinsics.hpp`), and bounded `Transfer-Encoding: chunked` tracking into a caller-owned `http_frame` context. In SlabFlux, it serves as the default `ProtocolParser` for `tcp_stream_defragmenter` (`core::pipeline_lane`, `hft::matrix_nexus`) and `tls_record_extractor` on fragmented or untrusted ingress streams.

- **Execution & Memory Contract:** Zero heap allocation, `noexcept`, linear $O(n)$ single-pass over incoming bytes with no backtracking.
- **Concurrency Model:** Stateless static parser; all per-connection parser state lives in the caller-supplied `http_frame` instance.

## 2. Incremental Resumability
When the parser reaches the end of an input buffer mid-token (for example, partial header names or split CRLF delimiters), `parse()` returns `parser_status::INCOMPLETE` and preserves the exact `parser_state` and consumed offsets inside `http_frame`. Once the next TCP segment arrives from `tcp_stream_defragmenter`, parsing resumes from the saved state without rescanning previously consumed bytes.

## 3. Computed-Goto Dispatch
Rather than a loop-wrapped `switch(state)` statement with a single shared indirect jump site, `baremetal_parser` uses a computed-goto dispatch table:

```cpp
static const void* const dispatch[] = {
    &&L_METHOD, &&L_URI, &&L_VERSION, &&L_HEADER_KEY, ...
};
goto *dispatch[(uint8_t)frame.internal_state];
```

Each state transition branches directly to its next target block, giving the CPU branch target buffer independent per-site history for state transitions.

## 4. Chunked Transfer Encoding & Bounds Enforcement
- Maintains explicit `CHUNK_SIZE` and `CHUNK_DATA` states for `Transfer-Encoding: chunked` streams.
- Tracks `accumulated_body_size` across fragments and rejects the frame immediately with a parser error status if the payload exceeds `MAX_BODY_SIZE`, bounding memory and CPU exposure against chunk-accumulation DoS inputs.

## 5. SIMD Delimiter Scanning
Hot token scans inside the stateful DFA delegate to AVX2 and AVX-512 helpers (`find_delimiter`, `find_two_chars`, `find_header_key_end`) so contiguous spans within fragmented packets still run at vector width.

## 6. Public API & Signatures
- `enum class parser_status` — Parse outcome (`OK`, `INCOMPLETE`, and explicit error codes for malformed syntax, invalid headers, or size-limit breaches).
- `class baremetal_parser`
  - `[[nodiscard]] static parser_status parse(std::string_view buffer, http_frame& frame) noexcept` — Primary resumable HTTP/1.x entry point.
  - `SLAB_FORCE_INLINE static bool iequals(std::string_view a, std::string_view b) noexcept` — Case-insensitive ASCII header comparison.
  - `SLAB_FORCE_INLINE static size_t find_delimiter(const char* ptr, size_t len, char del) noexcept` — SIMD single-character scan.
  - `SLAB_FORCE_INLINE static size_t find_header_key_end(const char* ptr, size_t len, size_t start_pos, char& out_c, bool& out_invalid) noexcept` — SIMD header-key scan with RFC token validation.
  - `SLAB_FORCE_INLINE static size_t find_two_chars(const char* ptr, size_t len, size_t start_pos, char c1, char c2, char& out_c) noexcept` — SIMD dual-delimiter scan.

## 7. Internal Dependencies
- [`slabflux/transport/http_frame.hpp`](../../../include/slabflux/transport/http_frame.hpp)
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
