# Foundation: TCP Wire Engine & Checksum Computation

**Header:** [`include/slabflux/net/tcp_wire_engine.hpp`](../../../include/slabflux/net/tcp_wire_engine.hpp)

## 1. Theoretical & Hardware Foundation
RFC 1071 defines the standard Internet Checksum as the 16-bit one's complement of the one's complement sum of all 16-bit words in the header and payload (plus pseudo-header). Because one's complement addition is associative and commutative, words can be accumulated in a wider 32-bit register and folded back to 16 bits at the end, reducing carry-propagation dependencies on the CPU's ALU.

`tcp_wire_engine` implements this reduction without heap allocations or branching in the inner loop:
- **Unaligned 16-Bit Aliasing (`alias_uint16_t`):** Uses `__attribute__((__may_alias__, aligned(1)))` on `uint16_t` so the compiler can safely emit unaligned 16-bit loads from arbitrary byte offsets without violating strict-aliasing rules. If the input buffer starts on an odd byte address, a single leading byte is folded first (respecting `__BYTE_ORDER__`) and the final 16-bit sum is byte-swapped to compensate.
- **32-Byte Unrolled Accumulation & 64 KB Carry Fold:** The main loop processes 32 bytes (16 `uint16_t` words) per iteration to amortize loop-control overhead and keep execution units saturated. To prevent 32-bit accumulator overflow on large segments (e.g., TSO/LRO buffers), the loop caps inner chunks at 65,536 bytes (`len > 65536 ? 65536 : (len & ~31ULL)`) and folds carries via `(sum & 0xFFFF) + (sum >> 16)` after each chunk.
- **Branchless Endian-Aware Tail & Final Fold:** Any remaining 2-byte words and a trailing odd byte are accumulated according to host endianness (`__ORDER_LITTLE_ENDIAN__`), followed by two branchless 32-to-16-bit folds and bitwise inversion (`~sum`).

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/net/tcp_wire_engine.hpp`](../../../include/slabflux/net/tcp_wire_engine.hpp)
- **Dependencies:** [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) (`SLAB_FORCE_INLINE`, `SL_EXPECT_FALSE`).
- **Verified Symbols & Invariants:**
  - `slabflux::net::alias_uint16_t` — `typedef uint16_t __attribute__((__may_alias__, aligned(1)))`.
  - `slabflux::net::tcp_wire_engine::compute_checksum(const void* data, size_t len, uint32_t initial_sum = 0) noexcept` — `static SLAB_FORCE_INLINE uint16_t` computing the RFC 1071 1's complement checksum over `data` seeded with `initial_sum` (used for IPv4/IPv6 pseudo-header accumulation).

## 3. References
1. **Braden, R., Borman, D., & Partridge, C.** (1988). *Computing the Internet Checksum*. RFC 1071.
