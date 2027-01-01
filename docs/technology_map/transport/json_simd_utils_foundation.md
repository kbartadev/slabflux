# Foundation: JSON SIMD Utilities (`json_simd_utils`)

**Header:** [`include/slabflux/transport/json_simd_utils.hpp`](../../../include/slabflux/transport/json_simd_utils.hpp)

## 1. Theoretical & Hardware Foundation

Scanning JSON strings for closing quotes (`"`), escape backslashes (`\`), and unescaped control characters (`< 32`, i.e., `0x00`–`0x1F`) is a primary hot spot in JSON lexing. Scalar byte-by-byte loops incur per-character branch mispredictions and underutilize wide execution units.

`json_simd_utils` accelerates this scan using data-parallel SIMD comparisons:

- **Branchless Control Character Clamping:** Rather than performing a signed/unsigned range comparison for `< 32`, each vector lane is clamped against `31` using unsigned byte maximum (`_mm512_max_epu8` / `_mm256_max_epu8`). Every byte `<= 31` becomes `31`, and an equality comparison against `31` identifies all control characters in two vector instructions without branches.
- **Zero-Check Fast Skip (AVX2):** In the AVX2 path, `_mm256_testz_si256(cmp, cmp)` checks whether any delimiter bit is set before invoking `_mm256_movemask_epi8`, avoiding movemask latency on clean 32-byte chunks.
- **Overlapping Unaligned Tail Loads:** When at least one full vector width (`64` bytes for AVX-512, `32` bytes for AVX2) is available at entry, any remaining tail shorter than the vector width is handled by loading an overlapping vector starting at `len - 64` (or `len - 32`) and masking out the already-scanned prefix bits (`mask &= ~((1ULL << shift) - 1)`). This avoids a scalar tail loop for vector-sized inputs while retaining a scalar loop for short inputs (`len - pos < 64` / `< 32`) or targets without AVX-512/AVX2.

## 2. Grounding in Codebase

Verified in [`include/slabflux/transport/json_simd_utils.hpp`](../../../include/slabflux/transport/json_simd_utils.hpp):

- **Namespace:** `slabflux::transport::json`
- **Function:** `find_string_delimiter(const char* buf, size_t len, size_t pos) noexcept` (annotated with `SLAB_FORCE_INLINE`).
  - Returns `std::string_view::npos` immediately if `pos >= len`.
  - **AVX-512 path (`__AVX512F__` && `__AVX512BW__`):** Active when `len - pos >= 64`. Uses `_mm512_loadu_si512`, `_mm512_cmpeq_epi8_mask` (against `'"'`, `'\\'`, and `31`), `_mm512_max_epu8`, and `__builtin_ctzll(mask)`, with an overlapping `len - 64` tail load.
  - **AVX2 path (`__AVX2__`):** Active when `len - pos >= 32`. Uses `_mm256_loadu_si256`, `_mm256_cmpeq_epi8`, `_mm256_max_epu8`, `_mm256_or_si256`, `_mm256_testz_si256`, `_mm256_movemask_epi8`, and `__builtin_ctz`, with an overlapping `len - 32` tail load.
  - **Scalar fallback:** Scans `pos < len` byte-by-byte for `c == '"' || c == '\\' || c < 32` when inputs are shorter than the vector threshold or SIMD macros are not enabled.

## 3. References

1. **Langdale, G., & Lemire, D.** (2019). *Parsing Gigabytes of JSON per Second*. VLDB Journal. (Mathematical foundation for branchlessly identifying structural characters within 256-bit SIMD lanes).
2. **Fog, A.** (2021). *Optimizing software in C++: An optimization guide for Windows, Linux and Mac platforms*. (Guidelines on overlapping unaligned vector loads to eliminate tail loop overhead).
