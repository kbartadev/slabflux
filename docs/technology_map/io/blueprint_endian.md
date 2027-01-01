# Blueprint: endian.hpp

**Header:** [`include/slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)

## 1. Architectural Role

`endian.hpp` provides zero-syscall, compile-time-evaluable and SIMD-accelerated byte-order translation between network byte order (big-endian) and host byte order for protocol headers and wire-format fields.

## 2. Core Components & API Quick-Reference

- **Namespace:** `slabflux::core`
- **Free Function:**
  - `template <typename T> SLAB_FORCE_INLINE static constexpr T byteswap_constexpr(T value) noexcept`: Compile-time integral byte-swapper supporting 1-, 2-, 4-, and 8-byte integral types (rejects `bool` via `static_assert`).
- **Class:** `endian`
  - `static constexpr uint16_t network_to_host16(uint16_t val) noexcept`
  - `static constexpr uint16_t host_to_network16(uint16_t val) noexcept`
  - `static constexpr uint32_t network_to_host32(uint32_t val) noexcept`
  - `static constexpr uint32_t host_to_network32(uint32_t val) noexcept`
  - `static constexpr uint64_t network_to_host64(uint64_t val) noexcept`
  - `static constexpr uint64_t host_to_network64(uint64_t val) noexcept`
  - `static void translate_header_128(void* header_ptr) noexcept`: In-place 16-byte translation of two 64-bit network-order values. Under `__AVX2__`, performs an unaligned 128-bit load (`_mm_loadu_si128`), byte-shuffle (`_mm_shuffle_epi8` with mask `7,6,5,4,3,2,1,0,15,14,13,12,11,10,9,8`), and unaligned store (`_mm_storeu_si128`). Otherwise falls back to two scalar `network_to_host64` operations.

## 3. Integration & Constraints

- **Endianness Check:** Scalar conversions branch at compile time using `if constexpr (std::endian::native == std::endian::little)`.
- **128-Bit Header Layout Assumption:** `translate_header_128` swaps two contiguous 64-bit fields (e.g., LSN and timestamp), not arbitrary 16-bit or 32-bit fields.
- **Buffer Requirement:** `header_ptr` passed to `translate_header_128` must point to at least 16 valid, writable bytes; alignment is not required (`loadu`/`storeu`).
- **Related Files:**
  - Header: [`include/slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
  - Foundation: [`foundation_endian.md`](foundation_endian.md)
