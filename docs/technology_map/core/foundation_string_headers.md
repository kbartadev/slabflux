# Foundation: Static & Smart String Representation

## 1. Theoretical & Hardware Foundation

Low-latency systems avoid `std::string` on the hot path because dynamic heap allocation (`malloc`/`free`) introduces non-deterministic latency, allocator lock contention, and pointer-chasing cache misses. SlabFlux addresses this with two complementary strategies:

1. **Compile-Time Bounded Strings (`fixed_string<Capacity>`)**:
   - Eliminates heap allocation and runtime Small String Optimization (SSO) branching by fixing the character buffer size (`Capacity + 1` bytes, null-terminated) as a non-type template parameter (NTTP).
   - Provides deterministic memory footprint, `constexpr` construction from string literals, and `SLAB_FORCE_INLINE` assignment via `std::copy_n`.
2. **Cache-Line-Aligned Chunked Strings (`string_chunk`, `fragmented_string`, `basic_smart_string<ChunkPool>`)**:
   - Uses a 48-byte inline SSO buffer (`fragmented_string::SSO_CAPACITY = 48`) to absorb short strings without touching any pool.
   - Overflow strings are stored as an intrusive singly linked list of fixed-size `string_chunk` slabs (`alignas(64)`, `sizeof(string_chunk) == 64`), each holding 48 payload bytes (`CAPACITY = 48`), a 4-byte `next_chunk_idx` (`END_OF_CHAIN = 0xFFFFFFFF`), a 4-byte `used_size`, and 8 bytes of padding.
   - Referencing chunks by 32-bit pool indices rather than raw pointers keeps `fragmented_string` relocatable across shared-memory arenas and avoids false sharing by isolating each chunk to a single 64-byte L1 cache line.

## 2. Grounding in Codebase

- [`include/slabflux/core/fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp):
  - `slabflux::core::fixed_string<uint32_t Capacity>`: Fixed-capacity, null-terminated stack/inline string (`data_[Capacity + 1]`, `length_`), with `assign()`, `clear()`, `view()`, `c_str()`, `size()`, `empty()`, and `operator==`.
- [`include/slabflux/core/string_chunk.hpp`](../../../include/slabflux/core/string_chunk.hpp):
  - `slabflux::core::string_chunk`: `alignas(64)` 64-byte slab (`static_assert(sizeof(string_chunk) == 64)`) with `CAPACITY = 48`, `END_OF_CHAIN = 0xFFFFFFFF`, `data[48]`, `next_chunk_idx`, `used_size`, and `_padding`.
  - `slabflux::core::fragmented_string`: Relocatable handle with `SSO_CAPACITY = 48`, `sso_buffer[48]`, `head_idx`, `total_length`, and `sso_size`.
- [`include/slabflux/core/string_service.hpp`](../../../include/slabflux/core/string_service.hpp):
  - `slabflux::core::string_service<ChunkPool>`: Stateless service operating on `fragmented_string` handles backed by a `ChunkPool` (with optional `ChunkPoolWithBatch` support).
- [`include/slabflux/core/smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp):
  - `slabflux::core::basic_smart_string<ChunkPool>`: RAII wrapper around `fragmented_string` and `string_service<ChunkPool>`, supporting copy/move, `operator=`, `operator+=`, `operator==`/`!=`, and `to_string()`.
- [`include/slabflux/core/global_string_pool.hpp`](../../../include/slabflux/core/global_string_pool.hpp):
  - `slabflux::core::string_matrix_pool<Capacity, Mode>`: Contiguous `mmap`/`VirtualAlloc`-backed pool of `string_chunk` slabs with `string_concurrency::spsc` and `string_concurrency::mpmc` modes.

## 3. References

1. Alexandrescu, Andrei. "fbstring: A highly optimized string class", Facebook Engineering, 2012.
2. Stroustrup, Bjarne. "The C++ Programming Language", 4th Edition (Memory Management).
