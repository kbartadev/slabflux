# Foundation: SIMD-Accelerated HTTP Parser (`baremetal_parser`)

## 1. Theoretical & Hardware Foundation
Character-by-character scalar loops in HTTP/1.1 parsing incur frequent branch mispredictions on unpredictable header and request-line lengths. `baremetal_parser` combines a computed-goto DFA with multi-tier SIMD vectorization (AVX-512, AVX2, SSE2, with scalar fallback) to locate delimiters and validate token characters in parallel:

- **Vectorized Delimiter Discovery (`find_delimiter`)**: Scans 64 bytes per iteration under AVX-512 (`_mm512_cmpeq_epi8_mask` + `__builtin_ctzll`), 32 bytes under AVX2 (`_mm256_cmpeq_epi8` + `_mm256_movemask_epi8` + `__builtin_ctz`), and 16 bytes under SSE2 (`_mm_cmpeq_epi8` + `_mm_movemask_epi8`), falling back to a scalar tail loop only for remaining bytes.
- **Combined Delimiter & Token-Character Validation (`find_header_key_end`)**: Under AVX2/SSE2, simultaneously checks each byte for `:` or `\n` and validates that all preceding header-key bytes lie in the printable ASCII token range `[33..126]` using signed comparisons (`_mm256_cmpgt_epi8(v_min, v)` and `_mm256_cmpgt_epi8(v, v_max)`), masking out bits at or after the delimiter index.
- **Fused Request-Line & Multi-Header Fast Paths**: In `parse(...)`:
  - At `pos == 0`, AVX-512 (64-byte load) and AVX2 (32-byte load) fast paths locate the first two `' '` delimiters and match `"HTTP/1.1"` via a 64-bit integer load (`0x312E312F50545448ULL`) plus `"\r\n"`, parsing `METHOD`, `URI`, and `VERSION` in a single pass before jumping directly to `L_HEADER_KEY`.
  - In `L_HEADER_KEY`, an AVX-512 64-byte window drains multiple complete headers from a single load by shifting `cmask`, `nmask`, and `bmask`, while an AVX2 32-byte fast path parses a complete header line in one load.
- **Branchless Case-Insensitive Comparison (`iequals`)**: Normalizes ASCII uppercase letters (`'A'..'Z'`) to lowercase via `ca |= (static_cast<unsigned int>(ca - 'A') <= 25) ? 0x20 : 0;` without character-class branching.

## 2. Grounding in Codebase
- [`include/slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp):
  - `enum class parser_status { OK, INCOMPLETE, ERROR, CHUNK_READY }`.
  - `class baremetal_parser`: `iequals`, `find_delimiter`, `find_header_key_end`, `find_two_chars`, and `parse(std::string_view buffer, http_frame& frame)`.
- Companion transport headers:
  - [`include/slabflux/transport/egress_envelope.hpp`](../../../include/slabflux/transport/egress_envelope.hpp): `tcp_stream_defragmenter` drives `ProtocolParser::parse` over per-connection `session_context` buffers.
  - [`include/slabflux/transport/baremetal_json_parser.hpp`](../../../include/slabflux/transport/baremetal_json_parser.hpp): `baremetal_json_parser` applies the same computed-goto + SIMD scanning pattern to JSON.
  - [`include/slabflux/transport/hpack.hpp`](../../../include/slabflux/transport/hpack.hpp): `hpack_decoder` decodes HTTP/2 compressed headers.

## 3. References
1. **Langdale, G., & Lemire, D.** (2019). *Parsing Gigabytes of JSON per Second*. VLDB Journal. (Branchless SIMD structural scanning).
2. **Ertl, M. A., & Gregg, D.** (2003). *Optimizing indirect branch prediction accuracy in virtual machine interpreters*. ACM SIGPLAN. (Computed-goto dispatch tables).
