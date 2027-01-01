# Foundation: Cognitive Stimulus ([`slabflux/ai/cognitive_stimulus.hpp`](../../../include/slabflux/ai/cognitive_stimulus.hpp))

## 1. Theoretical & Hardware Foundation
The `cognitive_stimulus` structure models a fixed-size, cache-aligned input record for deterministic AI inference. On x86-64 microarchitectures, L1/L2 cache lines are 64 bytes wide; unaligned or variable-length structures can split across cache-line boundaries, causing extra cache misses and store-forwarding stalls.

Key hardware and layout principles:
- **64-Byte Cache-Line Alignment**: Aligning the struct to `64` bytes ensures the header fields (`raw_token`, `confidence`, `source_lsn`, `_pad`) reside in the first cache line without straddling a 64-byte boundary.
- **1024-Byte Fixed Footprint**: Padding the structure to 1024 bytes (`16 * 64` bytes) makes its size an exact multiple of the 64-byte cache line and 512-bit (64-byte) AVX-512 register width, verified at compile time.
- **Zero-Overhead Construction**: A `constexpr` default constructor zero-initializes all fields without heap allocation or runtime initialization overhead.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/ai/cognitive_stimulus.hpp`](../../../include/slabflux/ai/cognitive_stimulus.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::ai::cognitive_stimulus` (`struct alignas(64)`):
    - `uint32_t raw_token` — input token identifier.
    - `float confidence` — scalar stimulus confidence/impulse weight.
    - `uint64_t source_lsn` — originating Log Sequence Number.
    - `uint32_t _pad` — explicit 4-byte padding.
    - `uint8_t _tensor_pad[1004]` — trailing padding bringing total struct size to 1024 bytes.
  - Constructors: `constexpr cognitive_stimulus() noexcept` (zero-initializes all members) and `cognitive_stimulus(uint32_t token, float conf)`.
  - Compile-time invariant: `static_assert(sizeof(cognitive_stimulus) % 64 == 0, ...)`.

## 3. References
1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*. (Cache-line alignment and hardware prefetcher behavior).
2. **Patterson, D. A., & Hennessy, J. L.** (2013). *Computer Organization and Design: The Hardware/Software Interface*. Morgan Kaufmann. (Cache associativity and block scaling).
