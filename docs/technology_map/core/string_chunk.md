# SlabFlux Core: String Chunk ([`slabflux/core/string_chunk.hpp`](../../../include/slabflux/core/string_chunk.hpp))

## 1. Architectural Overview
`string_chunk.hpp` defines the foundational fixed-size, cache-line-aligned (`64`-byte) storage primitives for SlabFlux's zero-heap string subsystem in `slabflux::core`. Standard `std::string` allocates variable-length buffers on the global heap (`malloc`/`new`), which introduces allocator lock contention, non-deterministic latency jitter, and raw virtual-memory pointers that cannot be safely relocated across slab pools or shared-memory arenas; placing unaligned string nodes adjacently in a pool also causes false sharing across CPU cores.

To eliminate these issues, SlabFlux represents variable-length text either inline via Small String Optimization (SSO, up to `48` bytes in `fragmented_string`) or as a `uint32_t` index-linked chain of 64-byte `string_chunk` slabs. Using 32-bit pool indices instead of raw pointers makes `fragmented_string` handles relocatable across shared or slab-backed memory pools. These primitives are consumed directly by [`string_service`](./string_service.md) ([`string_service.hpp`](../../../include/slabflux/core/string_service.hpp)) and `smart_string` ([`smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp)) whenever variable-length text must live inside slab-allocated events or shared-memory pools without heap allocations.

## 2. Data Structures, Memory Layout & Alignment
- `struct alignas(64) string_chunk`:
  - `static constexpr uint32_t CAPACITY = 48`: Maximum payload bytes per 64-byte chunk.
  - `static constexpr uint32_t END_OF_CHAIN = 0xFFFFFFFF`: Sentinel index marking the end of a chunk chain.
  - `char data[CAPACITY]`: Raw character payload (`48` bytes).
  - `uint32_t next_chunk_idx{ END_OF_CHAIN }`: Pool index of the next `string_chunk` in the chain (`4` bytes).
  - `uint32_t used_size{ 0 }`: Number of valid payload bytes stored in `data` (`4` bytes).
  - `uint64_t _padding{ 0 }`: Explicit padding (`8` bytes) to fill the exact 64-byte L1 cache line.
  - **Compile-time constraint**: `static_assert(sizeof(string_chunk) == 64, "string_chunk must be exactly one cache line");`.
- `struct fragmented_string`:
  - `static constexpr uint32_t SSO_CAPACITY = 48`: Maximum inline string length before spilling to `string_chunk` slabs.
  - `char sso_buffer[SSO_CAPACITY]{ 0 }`: Inline Small String Optimization buffer (`48` bytes).
  - `uint32_t head_idx{ 0xFFFFFFFF }`: Pool index of the first `string_chunk` (`0xFFFFFFFF` / `END_OF_CHAIN` when empty or in SSO mode).
  - `uint32_t total_length{ 0 }`: Total string length in bytes across SSO or all linked chunks.
  - `uint16_t sso_size{ 0 }`: Number of bytes stored in `sso_buffer` (`0` when chunked).

## 3. Algorithms, Concurrency & Invariants
- **Cache-Line Isolation**: `alignas(64)` and the `sizeof(string_chunk) == 64` assertion guarantee each chunk occupies exactly one L1 cache line, eliminating false sharing between adjacent chunks in a pool.
- **Dual-Mode Invariant**:
  - When `total_length <= SSO_CAPACITY` (and not yet spilled), payload resides in `sso_buffer` with `sso_size == total_length` and `head_idx == 0xFFFFFFFF`.
  - When stored as a chunk chain, `sso_size == 0` and `head_idx` points to the head `string_chunk` in the slab pool, terminated by `END_OF_CHAIN`.
- **Relocatability**: All links use `uint32_t` pool indices rather than virtual memory pointers, enabling zero-pointer-fixup storage in slab allocators and shared memory.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    struct alignas(64) string_chunk {
        static constexpr uint32_t CAPACITY = 48;
        static constexpr uint32_t END_OF_CHAIN = 0xFFFFFFFF;
        char data[CAPACITY];
        uint32_t next_chunk_idx{ END_OF_CHAIN };
        uint32_t used_size{ 0 };
        uint64_t _padding{ 0 };
    };

    struct fragmented_string {
        static constexpr uint32_t SSO_CAPACITY = 48;
        char sso_buffer[SSO_CAPACITY]{ 0 };
        uint32_t head_idx{ 0xFFFFFFFF };
        uint32_t total_length{ 0 };
        uint16_t sso_size{ 0 };
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
