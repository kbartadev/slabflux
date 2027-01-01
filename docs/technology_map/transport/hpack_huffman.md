# SlabFlux Transport: HPACK Huffman ([`slabflux/transport/hpack_huffman.hpp`](../../../include/slabflux/transport/hpack_huffman.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Decoding RFC 7541 Huffman-encoded HTTP/2 header strings at runtime typically requires either dynamically building a decode tree on startup (heap allocations and initialization latency) or maintaining large hand-written lookup tables in source code.
- **What It Is For & Where It Fits:** `slabflux::transport::hpack_huffman` generates the 257-symbol RFC 7541 Appendix B code table (`huffman_codes`) and its 513-node binary decode tree (`huffman_tree`) entirely at compile time via `constexpr`, placing an immutable 2052-byte read-only structure in `.rodata`. It is consumed directly by `hpack_decoder::decode_string()` in [`slabflux/transport/hpack.hpp`](../../../include/slabflux/transport/hpack.hpp).

## 1. Architectural Overview
- **Namespace**: `slabflux::transport::hpack_huffman`
- **Role in SlabFlux**: Compile-time static Huffman code table and binary decode tree for HPACK (RFC 7541 Appendix B), consumed by `hpack_decoder::decode_string()`.
- **Execution & Memory Model**: Zero runtime initialization and zero heap allocation. The 257-entry code table (`huffman_codes`) and the 513-node binary decode tree (`huffman_tree`) are evaluated entirely at compile time via `constexpr`, producing a compact read-only lookup structure in `.rodata` without source-code table bloat.
- **Concurrency Model**: Immutable `constexpr` global data; inherently thread-safe and lock-free across any number of reader threads.

## 2. Data Structures, Memory Layout & Alignment
- `struct huffman_node`:
  - `int16_t left`: Child index for bit `0` (positive value) or encoded leaf symbol `~sym` (negative value).
  - `int16_t right`: Child index for bit `1` (positive value) or encoded leaf symbol `~sym` (negative value).
  - Size: 4 bytes per node; 513 nodes total = 2052 bytes (`std::array<huffman_node, 513>`).
- `struct hpack_code`:
  - `uint32_t code`: Right-aligned Huffman bit pattern.
  - `uint8_t length`: Bit length of the Huffman code (5 to 30 bits).
- `static constexpr std::array<hpack_code, 257> huffman_codes`: RFC 7541 Appendix B Huffman code table for byte symbols `0..255` plus EOS symbol `256` (`{0x3fffffff, 30}`).
- `static constexpr std::array<huffman_node, 513> huffman_tree`: Compile-time generated full binary tree (`2 * 257 - 1 = 513` nodes).

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time Tree Generation (`generate_huffman_tree`)**:
  - Initializes all 513 `huffman_node` entries to `{0, 0}` with `next_free = 1` (index `0` is the root).
  - Iterates over all 257 symbols (`sym = 0..256`), walking bits from MSB (`len - 1`) down to LSB (`0`).
  - At internal bits (`i > 0`), allocates the next free node index when `left`/`right` is `0`, with defensive bounds clamping (`curr < 0 || curr >= 513`, `next_free >= 513`) and prefix-collision guards (`tree[curr].left < 0` / `tree[curr].right < 0`).
  - At the final bit (`i == 0`), stores the leaf symbol as `static_cast<int16_t>(~sym)` so that symbol `0` is encoded as `-1` (strictly negative), distinguishing all leaf symbols from internal node indices (`>= 0`).
- **Bit-by-Bit Traversal**: Callers start at `node = 0`, branch on `left` (`bit == 0`) or `right` (`bit == 1`), and when `node < 0`, recover the decoded byte via `~node` and reset `node = 0`.

## 4. Public API & Signatures
```cpp
namespace slabflux::transport::hpack_huffman {
    struct huffman_node {
        int16_t left;
        int16_t right;
    };

    struct hpack_code {
        uint32_t code;
        uint8_t length;
    };

    static constexpr std::array<hpack_code, 257> huffman_codes = { ... };
    static constexpr std::array<huffman_node, 513> generate_huffman_tree();
    static constexpr auto huffman_tree = generate_huffman_tree();
}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
