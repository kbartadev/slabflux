# SlabFlux Platform: External Bridge ([`slabflux/platform/external_bridge.hpp`](../../../include/slabflux/platform/external_bridge.hpp))

## 1. Architectural Overview
Scanning raw ingress TCP byte streams for protocol frame delimiters using scalar byte-by-byte loops or standard string/stream parsers creates CPU bottlenecks and branch misprediction overhead at the ingress boundary, especially when payloads must be sanitized before entering zero-copy internal pipelines.

`external_bridge` (`slabflux::platform`) performs non-deterministic-to-protocol boundary translation at ingress where raw external TCP buffers enter the SlabFlux Fabric. Implemented as a stateless utility class containing a single `static` hot-path method (`SLAB_HOT`), `external_bridge::ingest_and_sanitize` uses AVX2 256-bit SIMD instructions (`_mm256_loadu_si256`, `_mm256_cmpeq_epi8`, `_mm256_movemask_epi8`) to locate the 4-byte protocol magic delimiter `[0xAA, 0xBB, 0xCC, 0xDD]` in 32-byte strides and return a direct pointer to the payload start. It operates read-only on caller-supplied `const uint8_t*` buffers with zero heap allocations, zero internal mutable state, and full `noexcept` guarantees.

## 2. Data Structures, Memory Layout & Alignment
- `class external_bridge` — Stateless wrapper class with no member fields or alignment directives.
- **Protocol Magic Sequence**: Hardcoded 4-byte boundary delimiter `[0xAA, 0xBB, 0xCC, 0xDD]`.
- **Vector Width**: Processes 32-byte unaligned chunks via `__m256i` (`_mm256_loadu_si256`) when `__AVX2__` is defined.

## 3. Algorithms, Concurrency & Invariants
- **Minimum Frame Guard**: Immediately returns `nullptr` if `SL_EXPECT_FALSE(len < 32)`, ensuring the caller waits for a full 32-byte frame before vectorized scanning.
- **AVX2 Vectorized Delimiter Search** (guarded by `#if defined(__AVX2__)`):
  1. Broadcasts `0xAA` across a 256-bit register (`_mm256_set1_epi8(static_cast<char>(0xAA))`).
  2. Iterates in 32-byte strides (`for (size_t i = 0; i + 32 <= len; i += 32)`).
  3. Loads 32 bytes via unaligned load `_mm256_loadu_si256` and compares byte-wise equality (`_mm256_cmpeq_epi8`), extracting a 32-bit bitmask via `_mm256_movemask_epi8`.
  4. Iterates over set bits in `mask` using `__builtin_ctz(mask)` and clears the lowest set bit with `mask &= mask - 1`.
  5. For each candidate `0xAA` byte at `i + bit_idx`, verifies bounds (`i + bit_idx + 4 <= len`) and checks the remaining three magic bytes (`0xBB`, `0xCC`, `0xDD`). On match, returns `raw_tcp + i + bit_idx + 4` (pointer to the start of the payload).
- **Fallback / Tail Behavior**:
  - If `__AVX2__` is not defined, `ingest_and_sanitize()` returns `nullptr`.
  - Trailing bytes beyond the last full 32-byte block (`len % 32` remainder) are not scanned in a scalar tail loop; if no match is found within full 32-byte chunks, the function returns `nullptr`.
- **Concurrency**: Purely stateless and reentrant; safe for concurrent invocation across arbitrary threads on disjoint or shared read-only buffers.

## 4. Public API & Signatures
- `class external_bridge`
  - `SLAB_HOT static const uint8_t* ingest_and_sanitize(const uint8_t* raw_tcp, size_t len) noexcept`
    - **Parameters**: `raw_tcp` — pointer to raw ingress byte buffer; `len` — buffer length in bytes.
    - **Returns**: Pointer to the first byte immediately following the `[0xAA, 0xBB, 0xCC, 0xDD]` delimiter, or `nullptr` if `len < 32`, `__AVX2__` is unavailable, or no complete 4-byte delimiter is found within the 32-byte-aligned scan chunks.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
