# SlabFlux Net: Delta Compressor ([`slabflux/net/delta_compressor.hpp`](../../../include/slabflux/net/delta_compressor.hpp))

## 1. Architectural Overview

Byte-by-byte or scalar `memcmp` loops over large state buffers incur branch mispredictions and underutilize memory bandwidth when identifying modified regions for replication. In `slabflux::net`, `delta_compressor` provides a stateless, `SLAB_HOT` AVX-512 SIMD-accelerated diffing utility (`generate_delta`) that serves as the underlying diffing engine for `delta_broadcaster` and can be used directly wherever 64-byte-aligned POD state snapshots must be diffed at wire speed.

Built around pure-static, hot-path execution with aligned 512-bit loads (`_mm512_load_si512`, `_mm512_xor_si512`, `_mm512_test_epi64_mask`) and 2x loop unrolling (128-byte strides), `delta_compressor::generate_delta` scans contiguous 64-byte cache-line-aligned `current` and `previous` buffers and emits `delta_block` records (`offset` + 64-byte `data`) exclusively for modified 64-byte chunks.

## 2. Data Structures, Memory Layout & Alignment

### `struct delta_block`
Represents a single modified 64-byte memory segment:
- `uint32_t offset` — Element index offset (`byte_offset / sizeof(T)`) of the modified 64-byte block.
- `uint8_t data[64]` — Raw 64-byte payload copied from `current`.

### `class delta_compressor`
Stateless utility class exposing `generate_delta`.
- **Compile-Time Constraints (`static_assert` & Concepts)**:
  - Template constraint: `core::POD T`
  - `static_assert(sizeof(T) % 64 == 0, "Delta compression requires payloads to be a multiple of 64 bytes to prevent silent tail-data loss.")`
- **Alignment Invariant**: `current` and `previous` must be 64-byte aligned (`alignas(64)`), as `_mm512_load_si512` is used directly.

## 3. Algorithms, Concurrency & Invariants
`generate_delta(const T* current, const T* previous, size_t count, delta_block* out_deltas)`:
1. **Setup**: Computes `total_bytes = count * sizeof(T)` and initializes `v_all_ones = _mm512_set1_epi64(-1LL)`.
2. **Unrolled 128-Byte Main Loop** (`offset + 128 <= total_bytes`, step `128`):
   - Loads two consecutive 64-byte vectors from `current` (`v0`, `v1`) and `previous` (`p0`, `p1`) using aligned `_mm512_load_si512`.
   - Tests each pair for any differing bit via `_mm512_test_epi64_mask(_mm512_xor_si512(v, p), v_all_ones)` (guarded with `SL_EXPECT_FALSE`).
   - On mismatch, records `out_deltas[delta_count].offset = static_cast<uint32_t>(byte_offset / sizeof(T))` and stores the 64-byte vector into `out_deltas[delta_count++].data` via `_mm512_storeu_si512` (unaligned store, since `delta_block::data` is preceded by `uint32_t offset`).
3. **64-Byte Tail Check** (`if (offset + 64 <= total_bytes)`):
   - Performs the same aligned load, XOR-test, and unaligned store for the remaining 64-byte block.
4. **Return**: Returns `delta_count` (the number of `delta_block` entries written to `out_deltas`).

## 4. Public API & Signatures
- `template <core::POD T> SLAB_HOT static size_t generate_delta(const T* current, const T* previous, size_t count, delta_block* out_deltas)` — Compares `count` elements of `T` between `current` and `previous`, writes modified 64-byte blocks to `out_deltas`, and returns the number of emitted blocks.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
