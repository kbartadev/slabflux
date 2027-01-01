# SlabFlux I/O: Endian Math ([`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp))

## 1. Architectural Overview
Standard POSIX byte-order helpers (`htons`, `htonl`, `ntohs`, `ntohl`) lack 64-bit and 128-bit overloads, are not `constexpr` for compile-time protocol constants, and cannot vectorize multi-field network headers; meanwhile, naive byte-by-byte swaps add unnecessary instructions on little-endian hot paths. `slabflux::core::endian` and `slabflux::core::byteswap_constexpr` provide a zero-syscall, compile-time-evaluable translation layer between Network Byte Order (Big Endian) and Host Byte Order, which upstream wire-protocol parsers and serializers use to decode and encode network headers without runtime branches or allocations.

- **Execution & Memory Model:** Pure stateless `SLAB_FORCE_INLINE` functions (`constexpr` for 16-, 32-, and 64-bit scalar widths; AVX2 128-bit SIMD shuffle via `translate_header_128` or scalar 64-bit fallback for 16-byte headers). No heap allocation, no branching on runtime endianness, and no external library calls.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename T> byteswap_constexpr(T value)`**: Compile-time constrained by:
  `static_assert(std::is_integral_v<T> && !std::is_same_v<T, bool>, "byteswap_constexpr only supports integral types.");`
  Handles `sizeof(T)` of `1`, `2`, `4`, and `8` bytes via `if constexpr` bit-shifts and masks (returns `value` unchanged for other sizes).
- **`class endian`**: Stateless utility class containing only `static` `SLAB_FORCE_INLINE` methods.

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time Endianness Dispatch:** Scalar methods (`network_to_host{16,32,64}`, `host_to_network{16,32,64}`) check `if constexpr (std::endian::native == std::endian::little)` and call `byteswap_constexpr(val)`, compiling to a no-op on big-endian targets and `constexpr`-foldable shifts on little-endian targets.
- **128-Bit Header Translation (`translate_header_128`):**
  - **AVX2 path (`#if defined(__AVX2__)`):** Loads 16 unaligned bytes via `_mm_loadu_si128`, byte-swaps two 64-bit lanes in-place using `_mm_shuffle_epi8` with mask `(7, 6, 5, 4, 3, 2, 1, 0, 15, 14, 13, 12, 11, 10, 9, 8)`, and stores back via `_mm_storeu_si128`. Designed specifically for 128-bit headers containing two 64-bit fields (e.g., LSN and Timestamp).
  - **Scalar fallback (`#else`):** Swaps `p[0]` and `p[1]` as `std::uint64_t` via `network_to_host64`.

## 4. Public API & Signatures
In `namespace slabflux::core`:
```cpp
template <typename T>
SLAB_FORCE_INLINE static constexpr T byteswap_constexpr(T value) noexcept;

class endian {
public:
    SLAB_FORCE_INLINE static constexpr uint16_t network_to_host16(uint16_t val) noexcept;
    SLAB_FORCE_INLINE static constexpr uint16_t host_to_network16(uint16_t val) noexcept;
    SLAB_FORCE_INLINE static constexpr uint32_t network_to_host32(uint32_t val) noexcept;
    SLAB_FORCE_INLINE static constexpr uint32_t host_to_network32(uint32_t val) noexcept;
    SLAB_FORCE_INLINE static void translate_header_128(void* header_ptr) noexcept;
    SLAB_FORCE_INLINE static constexpr uint64_t network_to_host64(uint64_t val) noexcept;
    SLAB_FORCE_INLINE static constexpr uint64_t host_to_network64(uint64_t val) noexcept;
};
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
