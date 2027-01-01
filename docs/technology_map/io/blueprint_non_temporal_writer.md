# Blueprint: non_temporal_writer.hpp

**Header:** [`include/slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp)

## 1. Architectural Role
`non_temporal_writer` provides cache-bypassing vector streaming primitives in `namespace slabflux::core`. It dispatches non-temporal SIMD store instructions so sequential writes (such as logging or off-path telemetry) stream directly to memory controllers without polluting the L1–L3 cache hierarchy used by the hot path.

## 2. Core Components & API Quick-Reference

- **Concept `StreamableVector<V>`**:
  Constrains vector types to architecture-native streaming register widths: `sizeof(V) == 32 || sizeof(V) == 64`.
- **Trait `vector_stream_traits<std::size_t Width>`**:
  - `vector_stream_traits<64>::stream(void* dst, V vec)` (when `__AVX512F__` is defined): executes `_mm512_stream_si512(static_cast<__m512i*>(dst), reinterpret_cast<const __m512i&>(vec))`.
  - `vector_stream_traits<32>::stream(void* dst, V vec)`: executes `_mm256_stream_si256(static_cast<__m256i*>(dst), reinterpret_cast<const __m256i&>(vec))`.
- **Class `non_temporal_writer`** (all methods `static SLAB_FORCE_INLINE ... noexcept`):
  - `template <StreamableVector VecT> static void stream_write(void* dst, VecT vec) noexcept`:
    Validates alignment of `dst` to `sizeof(VecT)`, dispatches `vector_stream_traits<sizeof(VecT)>::stream(dst, vec)`, and issues `_mm_sfence()` to flush write-combining buffers.
  - `static void stream_write(void* dst, const void* src) noexcept`:
    Loads a 64-byte block via `_mm512_load_si512` (when `__AVX512F__` is defined) or a 32-byte block via `_mm256_load_si256` (when `__AVX2__` is defined) and forwards to `stream_write(dst, data)`. Falls back to `std::memcpy(dst, src, 32)` + `_mm_sfence()` when neither `__AVX512F__` nor `__AVX2__` is defined.

## 3. Integration & Constraints
- **Strict Alignment Invariant**: In `stream_write(dst, vec)`, `dst` **must** be aligned to `sizeof(VecT)` (32 bytes for AVX2, 64 bytes for AVX-512). Misalignment triggers `SLAB_HARDWARE_HALT()` via `SL_EXPECT_FALSE((reinterpret_cast<uintptr_t>(dst) & (sizeof(VecT) - 1)) != 0)`.
- **Source Alignment for Block Overload**: `stream_write(dst, src)` uses aligned loads (`_mm512_load_si512` / `_mm256_load_si256`), so `src` must also satisfy 64-byte (AVX-512) or 32-byte (AVX2) alignment on those paths.
- **Ordering**: Every `stream_write` call terminates with `_mm_sfence()`, making written data globally visible from write-combining buffers.
- **Header & Dependencies**: [`include/slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp).
