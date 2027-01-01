# Foundation: Hardware Topology & Alignment Overrides

## 1. Theoretical & Hardware Foundation

To prevent silent performance regressions from ABI drift, false sharing, or instruction-cache pollution, SlabFlux enforces layout and code-placement invariants at compile time and link time:

1. **Compile-Time Layout Verification (`consteval`)**:
   - Using `consteval` checks with `__builtin_offsetof`, structs can statically assert that hot members start on 64-byte cache-line boundaries (`Offset % 64 == 0`), reside at exact byte offsets, or are separated by at least 64 bytes (`abs_diff(Offset1, Offset2) >= 64`) to prevent false sharing.
2. **Hot/Cold Code Section Partitioning**:
   - Compiler attributes (`__attribute__((hot))`, `__attribute__((cold))`, `__attribute__((always_inline))`, `__attribute__((noinline))`, `__attribute__((section(".text.hot")))` on GCC/Clang; `__forceinline`, `__declspec(noinline)`, `#pragma section(".text$hot")` on MSVC) keep critical-path instructions contiguous in the L1 Instruction Cache while displacing error-handling paths (`handle_critical_error`, `SLAB_HARDWARE_HALT()`) out of the hot segment.
3. **Branch Prediction & Loop Hints**:
   - `SL_LIKELY` / `SL_UNLIKELY` (`__builtin_expect`) and `SLAB_FLAT_PATH` (`clang loop unroll(full)`, `vectorize(disable)`, `interleave(disable)`) guide code generation for deterministic branch layout.

## 2. Grounding in Codebase

- [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp):
  - `slabflux::core::layout_verifier`: `consteval` methods `enforce_cache_aligned<Offset>()`, `enforce_isolation<Offset1, Offset2>()`, and `enforce_offset<ActualOffset, ExpectedOffset>()`.
  - Macros: `SLAB_ENFORCE_OFFSET(Member, Offset, Type)`, `SLAB_ENFORCE_CACHE_ALIGNED(Member, Type)`, `SLAB_ENFORCE_ISOLATION(Member1, Member2, Type)`.
- [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp):
  - Placement and inlining macros: `SLAB_HOT`, `SLAB_FORCE_INLINE`, `SLAB_COLD`, `SL_ALIGN` (`alignas(64)`), `SL_SECTION_HOT`, `SLAB_EXPERT_HOT(name)`, `SLAB_RESTRICT`, `SL_LIKELY`/`SL_UNLIKELY`, `SL_EXPECT_TRUE`/`SL_EXPECT_FALSE`, `SLAB_FLAT_PATH`, `SLAB_IOPRIO_RT`, and `SLAB_HARDWARE_HALT()`.
  - Helpers: `slabflux::core::POD` concept, `slab_anchor_assert()`, `critical_path_step()`, `handle_critical_error()`, and `slabflux::hw::has_hugepage_support()`.
- [`include/slabflux/core/physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp):
  - `CACHE_LINE_SIZE = 64` and `padded_wrapper<T>`.

## 3. References

1. Intel Corporation. "Intel® 64 and IA-32 Architectures Optimization Reference Manual".
2. Sutter, Herb. "Hardware Destructive/Constructive Interference Size", C++ Working Paper P0154R1, 2016.
