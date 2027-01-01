# SlabFlux I/O: Non-Temporal Writer ([`slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard `memcpy` and normal cached stores allocate cache lines into L1/L2/L3 (Read-For-Ownership) before writing. When streaming high-volume sequential data such as journals or packet captures, these stores evict hot lookup tables, active state, and working sets from the CPU caches, degrading downstream compute latency.
- **What It Is For & Where It Fits:** `non_temporal_writer` (`slabflux::core`) is a stateless SIMD streaming utility used by SlabFlux journaling and capture paths to write 32-byte (AVX2) or 64-byte (AVX-512F) aligned blocks directly to memory via CPU Write-Combining buffers (`_mm256_stream_si256` / `_mm512_stream_si512`) and `_mm_sfence()`. Use it whenever a hot-path producer writes large sequential buffers that will not be immediately re-read by the same core, preserving L1/L2/L3 cache residency for active execution state.

## 1. Architectural Overview
- **Namespace**: `slabflux::core`
- **Role in SlabFlux**: Implements concept-verified, non-temporal SIMD streaming stores that bypass the L1/L2/L3 CPU cache hierarchy. Used when writing large sequential streams (such as journals or captures) so high-volume writes do not evict hot algorithmic state from the core's caches.
- **Execution & Memory Model**: Stateless utility class (`SLAB_FORCE_INLINE` static methods). Routes writes through CPU Write-Combining (WC) buffers using `_mm512_stream_si512` (AVX-512F) or `_mm256_stream_si256` (AVX2), followed by `_mm_sfence()` to flush WC buffers to memory.

## 2. Data Structures, Memory Layout & Alignment
- **`template <std::size_t Width> struct vector_stream_traits`**:
  - Primary template (unspecialized for unsupported widths).
  - `vector_stream_traits<64>` (guarded by `#if defined(__AVX512F__)`): `stream(void* dst, V vec)` invokes `_mm512_stream_si512`.
  - `vector_stream_traits<32>`: `stream(void* dst, V vec)` invokes `_mm256_stream_si256`.
- **`template <typename V> concept StreamableVector`**:
  - Constrains `V` to types with `sizeof(V) == 32 || sizeof(V) == 64`.
- **`class non_temporal_writer`**:
  - Stateless static-method class.

## 3. Algorithms, Concurrency & Invariants
- **Alignment Guard & Streaming Dispatch (`stream_write(void* dst, VecT vec)`)**:
  1. Verifies that `dst` is aligned to `sizeof(VecT)` bytes: `(reinterpret_cast<uintptr_t>(dst) & (sizeof(VecT) - 1)) != 0`. On misalignment (`SL_EXPECT_FALSE`), immediately invokes `SLAB_HARDWARE_HALT()` to prevent unaligned non-temporal store faults (`#GP`).
  2. Dispatches to `vector_stream_traits<sizeof(VecT)>::stream(dst, vec)`.
  3. Issues `_mm_sfence()` so non-temporal stores in the Write-Combining buffers are ordered and visible to subsequent readers/DMA engines.
- **Block Load-and-Stream Overload (`stream_write(void* dst, const void* src)`)**:
  - Under `__AVX512F__`: Loads 64 bytes via `_mm512_load_si512(src)` (requires 64-byte aligned `src`) and forwards to `stream_write(dst, data)`.
  - Under `__AVX2__`: Loads 32 bytes via `_mm256_load_si256` (requires 32-byte aligned `src`) and forwards to `stream_write(dst, data)`.
  - Fallback (non-AVX2/AVX-512): Copies 32 bytes via `std::memcpy(dst, src, 32)` and issues `_mm_sfence()`.

## 4. Public API & Signatures
- `template <std::size_t Width> struct vector_stream_traits`
- `template <typename V> concept StreamableVector = (sizeof(V) == 32 || sizeof(V) == 64);`
- `class non_temporal_writer`
  - `template <StreamableVector VecT> static SLAB_FORCE_INLINE void stream_write(void* dst, VecT vec) noexcept`
  - `static SLAB_FORCE_INLINE void stream_write(void* dst, const void* src) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
