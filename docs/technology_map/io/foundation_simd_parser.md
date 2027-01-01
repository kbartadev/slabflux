# Foundation: simd_parser.hpp

**Header:** [`include/slabflux/io/simd_parser.hpp`](../../../include/slabflux/io/simd_parser.hpp)

## 1. Theoretical & Hardware Foundation

- **Data-Parallel Delimiter Scanning:** Instead of scanning byte-by-byte with conditional branches, `structural_synthesis<Width>` broadcasts the target delimiter byte across a 256-bit (AVX2) or 512-bit (AVX-512) register and performs a parallel byte-wise equality comparison (`_mm512_cmpeq_epi8_mask` on AVX-512, or `_mm256_cmpeq_epi8` + `_mm256_movemask_epi8` on AVX2). The resulting bitmask is scanned with trailing-zero count (`slabflux::hw::tzcnt_64`) to locate the first delimiter offset in constant time without branch mispredictions.
- **SIMD Permutation Hashing:** `fast_hash` loads 32 bytes via `_mm256_loadu_si256`, permutes 64-bit lanes (`_mm256_permute4x64_epi64(chunk, 1)`), XORs the original and permuted vectors, and extracts the low 32-bit lane (`_mm256_extract_epi32(..., 0)`).
- **Register-Local ASCII-to-Integer Conversion:** To avoid SSE/AVX-to-GPR domain-crossing latency for short fixed-width fields, `fast_atoi_4` loads 4 ASCII digits as a `uint32_t`, subtracts `0x30303030` in parallel, and combines the four bytes in general-purpose registers using weights `1000`, `100`, `10`, and `1`.

## 2. Grounding in Codebase

- **Verified Header:** [`include/slabflux/io/simd_parser.hpp`](../../../include/slabflux/io/simd_parser.hpp) (namespace `slabflux::io`)
- **Verified Symbols & Invariants:**
  - `template <std::size_t Width> struct structural_synthesis`:
    - `identify(const char* data, char delim) noexcept`: returns a `uint64_t` match bitmask using `_mm512_loadu_si512` + `_mm512_cmpeq_epi8_mask` when `__AVX512F__` is defined and `Width == 64`, or `_mm256_loadu_si256` + `_mm256_movemask_epi8(_mm256_cmpeq_epi8(...))` otherwise.
  - `struct simd_parser`:
    - `NATIVE_WIDTH`: `64` under `#if defined(__AVX512F__)`, else `32`.
    - `find_delimiter(const char* data, char delim)`: returns `NATIVE_WIDTH` if `mask == 0`, else `slabflux::hw::tzcnt_64(mask)`.
    - `fast_hash(const char* data)`: computes 32-byte AVX2 XOR-permute hash returning `uint32_t`.
    - `fast_atoi_4(const char* data)`: GPR-based 4-digit ASCII-to-`uint32_t` conversion (`val -= 0x30303030`).
    - `template<uint32_t Offset> extract_u64(const char* data)`: unaligned 64-bit load at `data + Offset`.

## 3. References

1. **Lemire, D., & Boytsov, L.** (2015). *Decoding billions of integers per second through vectorization*. Software: Practice and Experience.
2. **Geoff Langdale, Daniel Lemire.** (2019). *Parsing Gigabytes of JSON per Second*. The VLDB Journal. (Foundational research for SIMD string parsing).
3. **Intel Corporation**. *Intel 64 and IA-32 Architectures Software Developer's Manual, Vol. 2A*: `TZCNT` and AVX2/AVX-512 comparison instructions.
