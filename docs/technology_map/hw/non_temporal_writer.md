# Foundation: non_temporal_writer.hpp

**Header:** [`include/slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp)

## Bibliography
1. Intel Corporation. "Intel® Intrinsics Guide" (Streaming SIMD Extensions, AVX2, AVX-512).

## 1. Architectural Overview
Namespace: `slabflux::core`

Standard `std::memcpy` and normal store instructions allocate destination cache lines into L1/L2/L3 caches (Read-For-Ownership), evicting hot working-set data such as state tables and active ring descriptors when writing bulk payloads to write-only output buffers or PCIe/IPC regions.

`non_temporal_writer.hpp` implements concept-constrained (`StreamableVector`) 32-byte (AVX2) and 64-byte (AVX-512) non-temporal streaming stores (`_mm256_stream_si256`, `_mm512_stream_si512`) terminated with `_mm_sfence()`. By routing writes through CPU write-combining buffers directly to memory and bypassing the L1–L3 cache hierarchy, `non_temporal_writer` preserves CPU cache locality on bulk output paths, IPC producers, and hardware-mapped writers.

## 2. Data Structures, Memory Layout & Alignment

### `vector_stream_traits<Width>`
Primary template `template <std::size_t Width> struct vector_stream_traits;` with width specializations:
- `vector_stream_traits<64>` (enabled when `__AVX512F__` is defined): calls `_mm512_stream_si512(static_cast<__m512i*>(dst), reinterpret_cast<const __m512i&>(vec))`.
- `vector_stream_traits<32>`: calls `_mm256_stream_si256(static_cast<__m256i*>(dst), reinterpret_cast<const __m256i&>(vec))`.

### `StreamableVector` Concept
```cpp
template <typename V>
concept StreamableVector = (sizeof(V) == 32 || sizeof(V) == 64);
```
Constrains vector arguments to 32-byte (AVX2) or 64-byte (AVX-512) register widths.

### `class non_temporal_writer`
Stateless utility class providing static `stream_write` overloads.

## 3. Algorithms, Concurrency & Invariants
- **Strict Alignment Guard**: In `stream_write(void* dst, VecT vec)`, `dst` is checked for alignment to `sizeof(VecT)` (`(reinterpret_cast<uintptr_t>(dst) & (sizeof(VecT) - 1)) != 0`) under `SL_EXPECT_FALSE`. Misalignment triggers `SLAB_HARDWARE_HALT()` immediately to prevent hardware general-protection faults on streaming store instructions.
- **Write-Combining Flush**: Every `stream_write` call ends with `_mm_sfence()` to ensure non-temporal stores in write-combining buffers are ordered and flushed to memory.
- **Pointer-Based Overload (`stream_write(void* dst, const void* src)`)**:
  - When `__AVX512F__` is defined: loads 64 bytes via `_mm512_load_si512(src)` and delegates to `stream_write(dst, data)` (requiring `src` and `dst` 64-byte alignment).
  - Else when `__AVX2__` is defined: loads 32 bytes via `_mm256_load_si256` and delegates to `stream_write(dst, data)` (requiring `src` and `dst` 32-byte alignment).
  - Otherwise: falls back to `std::memcpy(dst, src, 32)` followed by `_mm_sfence()`.

## 4. Public API & Signatures
- `template <std::size_t Width> struct vector_stream_traits`
  - `static SLAB_FORCE_INLINE void stream(void* dst, V vec) noexcept` (on specializations `<64>` under `__AVX512F__` and `<32>`)
- `template <typename V> concept StreamableVector`
- `class non_temporal_writer`:
  - `template <StreamableVector VecT> static SLAB_FORCE_INLINE void stream_write(void* dst, VecT vec) noexcept`
  - `static SLAB_FORCE_INLINE void stream_write(void* dst, const void* src) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
