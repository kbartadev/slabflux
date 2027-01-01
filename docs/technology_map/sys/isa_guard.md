# SlabFlux Sys: ISA Guard ([`isa_guard.hpp`](../../../include/slabflux/sys/isa_guard.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Executing advanced x86-64 instructions (`AVX-512`, `AVX2`, `WAITPKG`, `RDRAND`, architectural LBR) on silicon that lacks support triggers fatal `SIGILL` faults, whereas parsing `/proc/cpuinfo` through the OS introduces file I/O, heap allocations, and startup latency.
- **What It Is For & Where It Fits:** Provides zero-allocation, lock-free CPUID feature detection and tiered fallback evaluation before deterministic core initialization. It is invoked during startup by [`ignition_manifest.hpp`](../../../include/slabflux/rte/ignition_manifest.hpp) and [`sovereign_thread.hpp`](../../../include/slabflux/sys/sovereign_thread.hpp) via `verify_requirements()`, and queried via `detect()` by [`lbr_analyzer.hpp`](../../../include/slabflux/sys/lbr_analyzer.hpp), [`entropy_anchor.hpp`](../../../include/slabflux/sys/entropy_anchor.hpp), and [`entropy.hpp`](../../../include/slabflux/sys/entropy.hpp). Engineers should use it whenever gating SIMD, wait-state, or hardware-RNG code paths on host CPU capabilities.

## 1. Architectural Overview
The `isa_guard` class in namespace `slabflux::sys` provides CPU instruction set architecture (ISA) feature detection and validation for x86-64 hosts before deterministic core initialization. It is a stateless utility class with static methods only, designed to be invoked during startup/ignition on any thread without heap allocation, locking, or OS kernel mediation.

Rather than unconditionally terminating when advanced SIMD or wait-state extensions are absent, `isa_guard` supports tiered fallbacks so the runtime remains functional across heterogeneous x86-64 silicon while enabling higher-performance execution paths when available.

## 2. Data Structures, Memory Layout & Alignment
`isa_guard` holds no instance state and defines a single nested plain-old-data descriptor:

```cpp
struct features {
    bool has_sse42{false};
    bool has_avx2{false};
    bool has_avx512_f{false};
    bool has_avx512_vnni{false};
    bool has_waitpkg{false};
    bool has_shani{false};
    bool has_rdrand{false};
    bool has_lbr_capabilities{false};
};
```

No `alignas` or `static_assert` constraints are applied to `features` or `isa_guard`, as the struct is small, stack-allocated, and read only during initialization.

## 3. Algorithms, Concurrency & Invariants
`detect()` queries the processor directly via GCC/Clang `<cpuid.h>` intrinsics:

1. **Leaf 1 (`__get_cpuid(1, ...)`):**
   - `ECX` bit 20 -> `has_sse42` (SSE4.2)
   - `ECX` bit 30 -> `has_rdrand` (RDRAND)
2. **Leaf 7, Subleaf 0 (`__get_cpuid_count(7, 0, ...)`):**
   - `EBX` bit 5 -> `has_avx2` (AVX2)
   - `EBX` bit 16 -> `has_avx512_f` (AVX-512 Foundation)
   - `EBX` bit 29 -> `has_shani` (SHA-NI)
   - `ECX` bit 5 -> `has_waitpkg` (WAITPKG: `UMONITOR`/`UMWAIT`/`TPAUSE`)
   - `ECX` bit 11 -> `has_avx512_vnni` (AVX-512 VNNI)
   - `EDX` bit 19 -> `has_lbr_capabilities` (Architectural Last Branch Records, Sapphire Rapids+)

`verify_requirements()` calls `detect()` and evaluates the tiered fallback posture:
- **Baseline:** Standard 64-bit x86-64 silicon is sufficient; no exception is thrown.
- **WAITPKG fallback:** If `has_waitpkg` is `false`, the core poller falls back to `PAUSE`-based spin loops.
- **AVX-512 fallback:** If `has_avx512_f` is `false`, high-level AI/compute layers utilize 256-bit SIMD paths instead of 512-bit paths.

All methods are thread-safe and reentrant because they operate exclusively on local automatic variables and read-only CPUID instructions.

## 4. Public API & Signatures
- `struct isa_guard::features`: Feature bitmask structure initialized to `false` for all eight capabilities.
- `static features isa_guard::detect() noexcept`: Scans CPUID Leaf 1 and Leaf 7 (Subleaf 0) and returns a populated `features` struct. Never throws.
- `static void isa_guard::verify_requirements()`: Probes CPU features via `detect()` and documents/evaluates tiered fallback readiness.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
