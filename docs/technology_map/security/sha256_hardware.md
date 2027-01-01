# SlabFlux Security: SHA-256 Hardware ([`slabflux/security/sha256_hardware.hpp`](../../../include/slabflux/security/sha256_hardware.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** General-purpose cryptographic libraries such as OpenSSL incur function-call overhead, heap-allocated digest contexts, and generic software/table-driven compression paths that spill intermediate hash state between registers and memory. On low-latency TLS 1.3 and key-derivation paths, this introduces avoidable cache traffic and instruction overhead per 64-byte message block.
- **What It Is For & Where It Fits:** `sha256_hardware.hpp` provides a zero-allocation, stack-local SHA-256 primitive built on Intel SHA Extensions (SHA-NI) intrinsics (`<immintrin.h>`), keeping the 256-bit hash state resident in 128-bit XMM registers across contiguous blocks. It serves as the core hash primitive for `hmac_sha256_hardware`, `hkdf_hardware`, and TLS 1.3 transcript hashing in `slabflux::security`.

## 1. Architectural Overview
Namespace: `slabflux::security`

`sha256_hardware.hpp` implements zero-allocation SHA-256 hashing using Intel SHA Extensions (SHA-NI) intrinsics (`<immintrin.h>`), bypassing OpenSSL overhead and operating directly on L1-resident state.

- **Role in SlabFlux**: Core cryptographic hash primitive used by `hmac_sha256_hardware`, `hkdf_hardware`, and TLS 1.3 transcript hashing.
- **Execution & Memory Model**: Uses 128-bit SSE/SHA-NI registers (`__m128i`) to keep the 256-bit hash state (`ABEF` / `CDGH`) resident in XMM registers across contiguous 64-byte message blocks, eliminating per-block pack/unpack and store/load overhead.
- **Concurrency Model**: `sha256_hardware` is stateless; `sha256_state` is a self-contained value type (112 bytes with natural alignment) intended for stack-local or per-connection use without shared state.

## 2. Data Structures, Memory Layout & Alignment
- `struct sha256_hardware`:
  - `alignas(64) static constexpr uint32_t K256[64]` — standard FIPS 180-4 SHA-256 64-word round constant table, 64-byte aligned for `_mm_load_si128` aligned loads.
- `struct sha256_state`:
  - `uint32_t h[8]` — 256-bit working hash state, initialized to the standard SHA-256 IV (`0x6a09e667`, `0xbb67ae85`, `0x3c6ef372`, `0xa54ff53a`, `0x510e527f`, `0x9b05688c`, `0x1f83d9ab`, `0x5be0cd19`).
  - `uint8_t buffer[64]` — partial 512-bit block staging buffer, zero-initialized.
  - `uint32_t length{0}` — current valid byte count in `buffer` (`0..63`).
  - `uint64_t total_bytes{0}` — cumulative message length in bytes.

## 3. Algorithms, Concurrency & Invariants
- **Multi-Block SHA-NI Compression (`sha256_hardware::compress_blocks`)**:
  - Early-returns if `num_blocks == 0` (hinted unlikely via `SL_EXPECT_FALSE`).
  - Loads `state[0..7]` and permutes from `[A,B,C,D]` / `[E,F,G,H]` into Intel SHA-NI register layout `state0 = [A,B,E,F]` and `state1 = [C,D,G,H]`.
  - Byte-swaps each 16-byte chunk of the 64-byte input block from big-endian to little-endian using `_mm_shuffle_epi8` with `shuf_mask`.
  - Executes rounds `0..15` directly on `msg0..msg3` and rounds `16..63` using hardware message scheduling (`_mm_sha256msg1_epu32`, `_mm_alignr_epi8`, `_mm_sha256msg2_epu32`) and round evaluation (`_mm_sha256rnds2_epu32`).
  - Adds the saved initial `abcd`/`efgh` state (feed-forward) after each 64-round block, advancing `data += 64` while keeping `state0`/`state1` in registers across all `num_blocks`.
  - Rearranges `state0`/`state1` back to `[A..D]` and `[E..H]` and stores to `state[0..7]`.
- **Single-Block Compression (`sha256_hardware::compress_block`)**:
  - Delegates to `compress_blocks(state, block, 1)`.
- **RFC / FIPS 180-4 Padding & Finalization (`sha256_hardware::finalize`)**:
  - Appends `0x80` at `transcript_buffer[buffer_length++]`.
  - If `buffer_length > 56`, zero-pads to 64 bytes, compresses the block, and resets `buffer_length = 0`.
  - Zero-pads up to byte 56, writes `total_bytes * 8` as a 64-bit big-endian integer at bytes `56..63` (`core::endian::host_to_network64`), and compresses the final block.
  - Converts `state[0..7]` to big-endian word order via `core::endian::host_to_network32`.
- **Streaming Wrapper (`sha256_state::update` & `finalize`)**:
  - `update(data, len)` fills any existing partial `buffer`, compresses full 64-byte blocks directly from `data` via `compress_blocks`, and buffers any trailing `< 64` bytes.
  - `finalize(out)` invokes `sha256_hardware::finalize` and copies the 8 big-endian words into `out[32]`.
  - Note: `finalize()` mutates `h` and `buffer` in place; a `sha256_state` instance is single-use unless re-initialized.

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

struct sha256_hardware {
    alignas(64) static constexpr uint32_t K256[64] = { ... };

    static SLAB_HOT void compress_blocks(uint32_t state[8], const uint8_t* data, size_t num_blocks) noexcept;
    static SLAB_HOT void compress_block(uint32_t state[8], const uint8_t* block) noexcept;
    static SLAB_HOT void finalize(uint32_t state[8], uint8_t* transcript_buffer,
                                  uint32_t buffer_length, uint64_t total_bytes) noexcept;
};

struct sha256_state {
    uint32_t h[8]{ ... };
    uint8_t buffer[64]{0};
    uint32_t length{0};
    uint64_t total_bytes{0};

    SLAB_FORCE_INLINE void update(const uint8_t* data, size_t len) noexcept;
    SLAB_FORCE_INLINE void finalize(uint8_t out[32]) noexcept;
};

} // namespace slabflux::security
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
