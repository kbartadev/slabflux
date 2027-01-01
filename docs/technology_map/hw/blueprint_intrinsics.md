# Blueprint: Hardware Intrinsics

**Header:** [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)

## 1. Architectural Role

`intrinsics.hpp` provides a cross-compiler (MSVC, GCC, Clang) abstraction layer for low-level CPU instructions used on hot paths: zero-branch bit scanning, population counts, cache prefetch hints, spin-loop pauses, 64-bit byte swapping, and loop unrolling pragmas.

## 2. Core Components & API Quick-Reference

### Compiler Directives
- `SLAB_UNROLL_8`: Expands to `#pragma loop(unroll, 8)` (MSVC), `_Pragma("unroll 8")` (Clang), or `_Pragma("GCC unroll 8")` (GCC).

### Bit Manipulation (`slabflux::hw`)
- `inline int ctz32(uint32_t value) noexcept`: Trailing zero count; returns `32` when `value == 0`.
- `inline int ctz64(uint64_t value) noexcept`: Trailing zero count; returns `64` when `value == 0`.
- `inline uint32_t tzcnt_32(uint32_t val) noexcept`: Trailing zero count returning `uint32_t` (`32` if `val == 0`; header warns against passing `0`).
- `inline uint64_t tzcnt_64(uint64_t val) noexcept`: Trailing zero count returning `uint64_t` (`64` if `val == 0`).
- `inline int popcount64(uint64_t value) noexcept`: 64-bit population count (`__popcnt64` on MSVC, `__builtin_popcountll` on GCC/Clang).

### Cache Prefetching (`slabflux::hw`)
- `enum class prefetch_locality { LOW = 0, MEDIUM = 1, HIGH = 2, NTA = 3 }`: Maps to `_MM_HINT_T2`, `_MM_HINT_T1`, `_MM_HINT_T0`, and `_MM_HINT_NTA`.
- `template<prefetch_locality L = prefetch_locality::HIGH> inline void prefetch(const void* addr) noexcept`: Issues `_mm_prefetch` on `_MSC_VER` or `__x86_64__`.

### Spin-Wait & Endianness (`slabflux::hw`)
- `inline void cpu_pause() noexcept`: Emits `_mm_pause()` on MSVC/`__x86_64__` or `__builtin_ia32_pause()` otherwise.
- `inline uint64_t bswap64(uint64_t val) noexcept`: 64-bit byte swap (`_byteswap_uint64` on MSVC, `__builtin_bswap64` on GCC/Clang).

## 3. Integration & Constraints

- **Supported Compilers**: Enforces `#error` if compiled with anything other than MSVC, GCC, or Clang; includes `<intrin.h>` (MSVC) and `<immintrin.h>`.
- **Architecture Scope**: `prefetch()` is guarded by `#if defined(_MSC_VER) || defined(__x86_64__)` and is a no-op on non-x86_64 targets; `cpu_pause()` assumes x86 pause intrinsics.
- **Header**: [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- **Sibling Docs**: [foundation_intrinsics.md](foundation_intrinsics.md), [intrinsics.md](intrinsics.md)
