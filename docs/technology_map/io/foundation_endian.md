# Foundation: endian.hpp

**Header:** [`include/slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)

## 1. Theoretical & Hardware Foundation

Network protocols encode multi-byte integers in big-endian (network) byte order, whereas x86-64 hosts are little-endian. `endian.hpp` provides zero-syscall, compile-time-evaluable scalar byte-order translation alongside a 128-bit SIMD header swap:

- **Compile-Time Endian Dispatch:** Scalar helpers use `if constexpr (std::endian::native == std::endian::little)` so that on little-endian targets, `byteswap_constexpr<T>` performs bit-shifting/masking at compile time for constant expressions or lowers to single-instruction `bswap`/`ror` sequences at runtime, and becomes a no-op on big-endian targets.
- **128-Bit SIMD Byte Permutation:** `translate_header_128` translates a 16-byte protocol header containing two 64-bit fields (such as LSN and timestamp) in-place. When compiled with `__AVX2__`, it loads 16 bytes with `_mm_loadu_si128`, applies a 64-bit-lane byte-reversal mask `(7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 9, 8)` via `_mm_shuffle_epi8`, and stores the result with `_mm_storeu_si128`. Otherwise, it falls back to two scalar `network_to_host64` calls.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::core`):**
  - `template <typename T> constexpr T byteswap_constexpr(T value) noexcept`: `static_assert` enforces `std::is_integral_v<T> && !std::is_same_v<T, bool>`; handles `sizeof(T)` of `1`, `2`, `4`, and `8` bytes.
  - `class endian`:
    - `network_to_host16(uint16_t)` / `host_to_network16(uint16_t)`
    - `network_to_host32(uint32_t)` / `host_to_network32(uint32_t)`
    - `network_to_host64(uint64_t)` / `host_to_network64(uint64_t)`
    - `translate_header_128(void* header_ptr) noexcept`: 16-byte in-place 64-bit-pair byte swap using `_mm_shuffle_epi8` under `__AVX2__` or scalar `network_to_host64` fallback.

## 3. References

1. **Intel Corporation.** *Intel Intrinsics Guide*. (`_mm_shuffle_epi8`, `_mm_loadu_si128`, `_mm_storeu_si128`).
