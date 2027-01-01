# Blueprint: simd_parser.hpp

**Header:** [`include/slabflux/io/simd_parser.hpp`](../../../include/slabflux/io/simd_parser.hpp)

## 1. Architectural Role
`simd_parser` provides branchless, compile-time width-selected SIMD and GPR parsing primitives in `namespace slabflux::io` for scanning delimiters, hashing fixed headers, and converting fixed-width ASCII integers on the ingress hot path.

## 2. Core Components & API Quick-Reference

- **Template Struct `structural_synthesis<std::size_t Width>`**:
  - `static SLAB_FORCE_INLINE uint64_t identify(const char* data, char delim) noexcept`:
    - When `__AVX512F__` is defined and `Width == 64`: loads 64 unaligned bytes (`_mm512_loadu_si512`) and returns `_mm512_cmpeq_epi8_mask(chunk, _mm512_set1_epi8(delim))`.
    - Otherwise: loads 32 unaligned bytes (`_mm256_loadu_si256`) and returns `_mm256_movemask_epi8(_mm256_cmpeq_epi8(chunk, _mm256_set1_epi8(delim)))`.
- **Struct `simd_parser`** (all methods `static SLAB_FORCE_INLINE ... noexcept`):
  - `static constexpr size_t NATIVE_WIDTH`: `64` if `__AVX512F__` is defined, else `32`.
  - `static uint32_t find_delimiter(const char* data, char delim) noexcept`:
    Calls `structural_synthesis<NATIVE_WIDTH>::identify(data, delim)` and returns `NATIVE_WIDTH` if `mask == 0`, else `slabflux::hw::tzcnt_64(mask)`.
  - `static uint32_t fast_hash(const char* data) noexcept`:
    Loads 32 bytes via `_mm256_loadu_si256`, XORs with `_mm256_permute4x64_epi64(chunk, 1)`, and extracts lane `0` via `_mm256_extract_epi32(..., 0)`.
  - `static uint32_t fast_atoi_4(const char* data) noexcept`:
    Loads 4 bytes as `uint32_t`, subtracts `0x30303030` in GPR, and computes `((val & 0xFF) * 1000) + (((val >> 8) & 0xFF) * 100) + (((val >> 16) & 0xFF) * 10) + ((val >> 24) & 0xFF)`.
  - `template <uint32_t Offset> static uint64_t extract_u64(const char* data) noexcept`:
    Returns `*reinterpret_cast<const uint64_t*>(data + Offset)`.

## 3. Integration & Constraints
- **Readable Buffer Window**: `find_delimiter` unconditionally loads `NATIVE_WIDTH` bytes (`64` with AVX-512, `32` with AVX2), and `fast_hash` unconditionally loads `32` bytes; callers must ensure at least that many readable bytes from `data` to avoid page-boundary faults.
- **Input Assumptions**: `fast_atoi_4` assumes 4 valid little-endian ASCII digit bytes (`'0'`–`'9'`) with no sign or whitespace handling. `extract_u64<Offset>` performs a direct unaligned `uint64_t` dereference at `data + Offset`.
- **Header & Dependencies**: [`include/slabflux/io/simd_parser.hpp`](../../../include/slabflux/io/simd_parser.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp).
