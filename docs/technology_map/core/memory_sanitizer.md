# SlabFlux Core: Memory Integrity, Scrubbing & Numerical Sanitization

## 1. Architectural Overview
Silent memory corruption (buffer overruns, use-after-free, bit-flips in long-lived slabs) and non-finite floating-point values (`NaN`/`Inf` or numerical drift) in vectorized compute pipelines are difficult to catch with standard C++ bounds checks or scalar validation without stalling the hot path.

SlabFlux addresses these across `slabflux::core`, `slabflux::sys`, and `slabflux::compute` with four memory and numerical integrity primitives: `integrity_wrapper<T>` and `poison_block` in [`integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp) for head/tail boundary canary checking and debug poisoning; `integrity_validator` in [`integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp) for hardware-accelerated SSE4.2 CRC32-C checksum verification; `slab_scrubber` in [`slab_scrubber.hpp`](../../../include/slabflux/sys/slab_scrubber.hpp) for background slab segment verification; and `numerical_sanitizer` in [`numerical_sanitizer.hpp`](../../../include/slabflux/compute/numerical_sanitizer.hpp) for AVX-512 floating-point `NaN`/`Inf`/drift detection and stabilization. Use these primitives when hardening pooled slabs, validating memory segments, or guarding vectorized float pipelines. Note that there is no `memory_sanitizer.hpp` in `include/slabflux/`; memory integrity and sanitization are implemented across the four headers listed above.

## 2. Data Structures, Memory Layout & Alignment
- **`template<typename T> struct integrity_wrapper`** ([`integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp)):
  - `uint64_t head_canary`: Expected magic value `0xCAFEBABECAFEBABE`.
  - `T payload`: Wrapped user object.
  - `uint64_t tail_canary`: Expected magic value `0xDEADBEEFDEADBEEF`.
- **`class integrity_validator`** ([`integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp)): Stateless CRC32-C validator.
- **`class slab_scrubber`** ([`sys/slab_scrubber.hpp`](../../../include/slabflux/sys/slab_scrubber.hpp)): Stateless background slab integrity checker.
- **`template<typename T, size_t Capacity> struct numerical_sanitizer`** ([`compute/numerical_sanitizer.hpp`](../../../include/slabflux/compute/numerical_sanitizer.hpp)):
  - Paired with `stability_guard<Policy>` (`baseline_stabilizer` and `neighbor_weighted_stabilizer`) operating on 512-bit `__m512` vectors (16 `float` lanes per iteration).

## 3. Algorithms, Concurrency & Invariants
- **Canaries & Debug Poisoning (`integrity_guard.hpp`):**
  - `poison_block(void* ptr, size_t size)` fills `[ptr, ptr + size)` with `0xA5` via `std::memset` when `SLAB_DEBUG` is defined (no-op in release builds).
  - `verify_canary(const uint64_t* canary, uint64_t expected)` checks `*canary == expected`.
- **Pipelined CRC32-C (`integrity_validator::compute_crc32c`):**
  - Starts with `crc = 0xFFFFFFFF` and processes 16-byte chunks using two sequential `_mm_crc32_u64` intrinsics per iteration, followed by an optional 8-byte chunk and a branchless masked tail fold (`std::memcpy` into a `uint64_t` masked by `(1ULL << (remaining * 8)) - 1`).
  - `verify_or_panic` invokes `handle_critical_error("CRITICAL: Bit-corruption detected in Memory!")` on mismatch.
- **Background Scrubbing (`slab_scrubber::scrub_segment`):**
  - Computes `core::integrity_validator::compute_checksum(start, len)` and calls `core::handle_critical_error("Slab Corruption Detected!")` if it differs from `expected_hash`.
- **AVX-512 Numerical Sanitization (`numerical_sanitizer::sanitize`):**
  - Loads 16 floats per step with `_mm512_load_ps`, detects NaN/Inf via `_mm512_cmp_ps_mask(v_data, v_data, _CMP_UNORD_Q)`, and optionally checks `|v_data - v_ref| > critical_drift` against `reference`.
  - When `invalid_mask != 0`, accumulates into `cumulative_mask` and applies `stability_guard<Policy>` (replacing invalid lanes with `baseline` or neighbor-interpolated values).

## 4. Public API & Usage
- `integrity_guard.hpp`: `integrity_wrapper<T>`, `poison_block(void* ptr, size_t size) noexcept`, `verify_canary(const uint64_t* canary, uint64_t expected) noexcept`.
- `integrity_validator.hpp`: `compute_crc32c(const void* data, size_t len) noexcept`, `compute_checksum(...) noexcept`, `verify_or_panic(const void* data, size_t len, uint64_t expected)`.
- `slab_scrubber.hpp`: `void scrub_segment(void* start, size_t len, uint64_t expected_hash)`.
- `numerical_sanitizer.hpp`: `template<typename GuardPolicy = baseline_stabilizer> static uint64_t sanitize(T* elements, T baseline, bool weighted = false, const T* reference = nullptr, T critical_drift = 0) noexcept`.

## 5. Linked Headers & Related Docs
- [`include/slabflux/core/integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp)
- [`include/slabflux/core/integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp)
- [`include/slabflux/sys/slab_scrubber.hpp`](../../../include/slabflux/sys/slab_scrubber.hpp)
- [`include/slabflux/compute/numerical_sanitizer.hpp`](../../../include/slabflux/compute/numerical_sanitizer.hpp)
- [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
