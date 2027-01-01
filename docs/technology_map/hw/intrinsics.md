# Foundation: intrinsics.hpp

**Header:** [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)

## Bibliography
1. Intel Corporation. "Intel® 64 and IA-32 Architectures Software Developer’s Manual".

## 1. Architectural Overview
Namespace: `slabflux::hw`

Low-latency bit-scanning, popcount, byte-swapping, cache prefetching, spin-loop yielding, and loop unrolling rely on compiler-specific builtins (`__builtin_ctzll`, `_BitScanForward64`, `_mm_prefetch`, `_mm_pause`, `#pragma unroll`), which break portability across GCC, Clang, and MSVC. Additionally, raw hardware `ctz`/`tzcnt` builtins have undefined behavior when passed `0`.

`intrinsics.hpp` serves as SlabFlux's foundational compiler-abstraction layer, wrapping compiler-specific built-ins and pragmas across MSVC, Clang, and GCC (and failing compilation with `#error` on unsupported compilers). It exposes portable, branchless bit manipulation (`ctz32`, `ctz64`, `tzcnt_32`, `tzcnt_64`, `popcount64`) with explicit zero-input guards, `bswap64`, `prefetch<L>`, `cpu_pause`, and `SLAB_UNROLL_8`. It is included across nearly every low-latency subsystem—including [`hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`validation_pool.hpp`](../../../include/slabflux/core/validation_pool.hpp), [`stall_free_nexus.hpp`](../../../include/slabflux/hft/stall_free_nexus.hpp), [`zero_copy_egress.hpp`](../../../include/slabflux/hft/zero_copy_egress.hpp), [`simd_parser.hpp`](../../../include/slabflux/io/simd_parser.hpp), and [`simd_ring_buffer.hpp`](../../../include/slabflux/compute/simd_ring_buffer.hpp)—whenever portable hardware primitives are required.

## 2. Data Structures, Memory Layout & Alignment

### `enum class prefetch_locality`
Selects the cache-hierarchy target for `prefetch()`:
- `LOW = 0` (`_MM_HINT_T2`)
- `MEDIUM = 1` (`_MM_HINT_T1`)
- `HIGH = 2` (`_MM_HINT_T0`)
- `NTA = 3` (`_MM_HINT_NTA`, non-temporal)

### Compiler Directives
- `SLAB_UNROLL_8`: Expands to `__pragma(loop(unroll, 8))` on MSVC, `_Pragma("unroll 8")` on Clang, and `_Pragma("GCC unroll 8")` on GCC.

## 3. Algorithms, Concurrency & Invariants
- **Trailing-Zero Counting (`ctz32`, `ctz64`, `tzcnt_32`, `tzcnt_64`)**:
  - Uses `_BitScanForward` / `_BitScanForward64` on MSVC and `__builtin_ctz` / `__builtin_ctzll` on GCC/Clang.
  - All four functions explicitly guard against zero inputs and return the bit width (`32` or `64`) when the input is `0` (note: the doc comment on `tzcnt_32` still warns that `val` must not be `0`, though the implementation guards `val ? ... : 32`).
- **Population Count (`popcount64`)**: Uses `__popcnt64` on MSVC and `__builtin_popcountll` on GCC/Clang.
- **Compile-Time Prefetch Dispatch (`prefetch<L>`)**: Uses `if constexpr` on `prefetch_locality` to emit `_mm_prefetch` with the corresponding `_MM_HINT_*` constant on `_MSC_VER` or `__x86_64__`.
- **Spin-Loop Yield (`cpu_pause`)**: Emits `_mm_pause()` on `_MSC_VER` or `__x86_64__`, and `__builtin_ia32_pause()` otherwise.
- **Byte Swap (`bswap64`)**: Uses `_byteswap_uint64` on MSVC and `__builtin_bswap64` on GCC/Clang.

## 4. Public API & Signatures
- Macro: `SLAB_UNROLL_8`
- `enum class prefetch_locality { LOW = 0, MEDIUM = 1, HIGH = 2, NTA = 3 };`
- `inline int ctz32(uint32_t value) noexcept`
- `inline int ctz64(uint64_t value) noexcept`
- `inline uint32_t tzcnt_32(uint32_t val) noexcept`
- `inline uint64_t tzcnt_64(uint64_t val) noexcept`
- `inline int popcount64(uint64_t value) noexcept`
- `template<prefetch_locality L = prefetch_locality::HIGH> inline void prefetch(const void* addr) noexcept`
- `inline void cpu_pause() noexcept`
- `inline uint64_t bswap64(uint64_t val) noexcept`
