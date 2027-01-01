# SlabFlux Compute: Replay Validator ([`replay_validator.hpp`](../../../include/slabflux/compute/replay_validator.hpp))

## 1. Architectural Overview
Verifying bit-exact state equivalence across nodes or after journal replay with cryptographic hashes (e.g., SHA-256) is too slow for high-frequency checkpoints, while a naive single-accumulator CRC32 loop serializes on the 3-cycle latency of `_mm_crc32_u64` and underutilizes modern x86 execution ports. `slabflux::compute::compute_state_hash` solves this by providing a fast, hardware-accelerated 64-bit CRC32C fingerprint of any state object using 3-way interleaved accumulators (`h1`, `h2`, `h3`) to saturate all three CRC execution ports simultaneously. Used by `simd_engine` to hash `domain_state_`, it enables immediate, deterministic divergence detection during replay and failover verification.

- **Namespace:** `slabflux::compute`
- **Execution & Memory Model:** Stateless, header-only, `noexcept` utility using x86 hardware CRC32C intrinsics (`<immintrin.h>`). Performs no dynamic allocation and operates directly on the memory representation of `T`.

## 2. Data Structures, Memory Layout & Alignment
This header defines no structs or classes; it operates generically on `const T& state` by reinterpreting its storage as an array of `uint64_t` words (`n = sizeof(T) / 8`).
- **Note on Size Granularity:** Because `n = sizeof(T) / 8` uses integer division, trailing bytes when `sizeof(T)` is not a multiple of 8 are not included in the loop, and `reinterpret_cast<const uint64_t*>(&state)` assumes `T` is suitably aligned and trivially inspectable as 64-bit words.

## 3. Algorithms, Concurrency & Invariants
- **3-Way Interleaved Hardware CRC32 Pipeline (`compute_state_hash`):**
  - Modern Intel CPUs expose 3 independent execution ports capable of dispatching `_mm_crc32_u64` concurrently. A single-accumulator CRC loop serializes on the 3-cycle latency of `_mm_crc32_u64`.
  - To saturate all 3 hardware ALUs simultaneously, `compute_state_hash` initializes three independent accumulators:
    - `h1 = 0x12345678`
    - `h2 = 0x87654321`
    - `h3 = 0xDEADBEEF`
  - **Main Unrolled Loop:** Processes 3 `uint64_t` words per iteration (`i + 3 <= n`, `i += 3`):
    - `h1 = _mm_crc32_u64(h1, p[i])`
    - `h2 = _mm_crc32_u64(h2, p[i + 1])`
    - `h3 = _mm_crc32_u64(h3, p[i + 2])`
  - **Tail Loop:** Any remaining 64-bit words (`i < n`) are folded into `h1` via `_mm_crc32_u64(h1, p[i])`.
  - **Final Fold:** Returns `h1 ^ h2 ^ h3`.
- **Concurrency:** Purely read-only over `state`; thread-safe as long as `state` is not concurrently mutated.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {

    template<typename T>
    inline uint64_t compute_state_hash(const T& state) noexcept;

} // namespace slabflux::compute
```

- `compute_state_hash(const T& state) noexcept`: Computes and returns a 64-bit interleaved hardware CRC32 hash over `sizeof(T) / 8` 64-bit words of `state`.

## 5. Internal Dependencies
None (uses `<cstdint>` and `<immintrin.h>` only).
