# Foundation: Hardware Intrinsics ([`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp))

## 1. Theoretical & Hardware Foundation
Low-latency hot paths depend on direct access to single-cycle CPU bit-manipulation, cache-hint, spin-wait, and byte-swap instructions without compiler-specific `#ifdef` clutter in business logic:

- **Bit-Scanning & Population Count**: Trailing-zero counts (`TZCNT` / `BSF`, via `__builtin_ctz` / `__builtin_ctzll` or `_BitScanForward` / `_BitScanForward64`) and population counts (`POPCNT`, via `__builtin_popcountll` or `__popcnt64`) locate set bits in presence bitmasks and count active flags in $O(1)$ without loops.
- **Cache Prefetching & Spin-Loop Yielding**: `_mm_prefetch` hints (`T0`, `T1`, `T2`, `NTA`) stage memory ahead of consumption, while `_mm_pause` / `__builtin_ia32_pause` reduces pipeline power and memory-order violation penalties in spin loops.
- **Endianness & Loop Unrolling**: `bswap64` maps directly to hardware byte-swap instructions (`__builtin_bswap64` / `_byteswap_uint64`), and `SLAB_UNROLL_8` abstracts unroll pragmas across MSVC, Clang, and GCC.

## 2. Grounding in Codebase
- [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp):
  - `SLAB_UNROLL_8`: Compiler-portable loop-unroll macro for MSVC (`__pragma(loop(unroll, 8))`), Clang (`_Pragma("unroll 8")`), and GCC (`_Pragma("GCC unroll 8")`).
  - Bit manipulation in `slabflux::hw`: `ctz32(uint32_t)`, `ctz64(uint64_t)`, `tzcnt_32(uint32_t)`, `tzcnt_64(uint64_t)`, and `popcount64(uint64_t)`.
  - Cache & spin control: `prefetch_locality` enum (`LOW`, `MEDIUM`, `HIGH`, `NTA`), `prefetch<L>(const void* addr)`, and `cpu_pause()`.
  - Byte-order conversion: `bswap64(uint64_t val)`.

## 3. References
1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*. (SIMD, bit-manipulation, and cache management).
