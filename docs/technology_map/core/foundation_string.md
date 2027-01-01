# Foundation: Text Representation

## 1. Theoretical & Hardware Foundation

Low-latency text representation avoids unbounded heap allocations (`malloc`/`free`) and pointer chasing by bounding storage layouts to fixed compile-time capacities or cache-line-sized pool slabs:

- **Compile-Time Bounded Inline Strings:** When maximum string length is known at compile time, embedding a fixed-capacity character buffer and length counter directly in the struct eliminates Small String Optimization (SSO) branching and dynamic allocation entirely.
- **Cache-Line Slab Chaining with Relocatable Indices:** Variable-length strings use a 48-byte inline SSO buffer for short payloads and fall back to a chain of 64-byte (`alignas(64)`) pool-allocated chunks (`48` payload bytes + `next_chunk_idx` + `used_size` + padding). Using 32-bit indices (`0xFFFFFFFF` sentinel) instead of 64-bit pointers keeps handles relocatable and compact.
- **Lock-Free Physical Memory Residency:** Backing the chunk pool with contiguous `mmap` memory (`MAP_HUGETLB | MAP_HUGE_2MB`, `MAP_LOCKED`, `MAP_POPULATE` with fallbacks) ensures O(1) index-to-pointer arithmetic. In MPMC mode, packing a 32-bit version counter into the upper bits of a 64-bit atomic `free_head_` prevents the ABA problem on CAS; in SPSC mode, a non-atomic `local_head_` eliminates CAS overhead altogether.

## 2. Grounding in Codebase

- [`include/slabflux/core/fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp)
  - `slabflux::core::fixed_string<uint32_t Capacity>`: Stores `char data_[Capacity + 1]` and `uint32_t length_`; provides `constexpr` construction, `assign()`, `clear()`, `view()`, `c_str()`, `size()`, `empty()`, `operator==`, and `operator<<`.
- [`include/slabflux/core/string_chunk.hpp`](../../../include/slabflux/core/string_chunk.hpp)
  - `slabflux::core::string_chunk` (`alignas(64)`, `sizeof == 64`): `CAPACITY = 48`, `END_OF_CHAIN = 0xFFFFFFFF`, `char data[48]`, `uint32_t next_chunk_idx`, `uint32_t used_size`, `uint64_t _padding`.
  - `slabflux::core::fragmented_string`: `SSO_CAPACITY = 48`, `char sso_buffer[48]`, `uint32_t head_idx`, `uint32_t total_length`, `uint16_t sso_size`.
- [`include/slabflux/core/string_service.hpp`](../../../include/slabflux/core/string_service.hpp)
  - `slabflux::core::ChunkPoolWithBatch` concept and `slabflux::core::string_service<ChunkPool>`: Implements SSO fast path (`<= 48` bytes) and batched chunk allocation/reclamation (`make_batch`/`release_batch` up to 64 chunks per batch).
- [`include/slabflux/core/global_string_pool.hpp`](../../../include/slabflux/core/global_string_pool.hpp)
  - `slabflux::core::string_concurrency` (`spsc`, `mpmc`) and `slabflux::core::string_matrix_pool<Capacity, Mode>`: Contiguous `mmap`-backed chunk pool with 64-bit versioned `free_head_` (MPMC) or `local_head_` (SPSC) and `_mm_prefetch(..., _MM_HINT_T0)`.
- [`include/slabflux/core/smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp)
  - `slabflux::core::basic_smart_string<ChunkPool>`: RAII handle managing a `fragmented_string` via `string_service<ChunkPool>`.

## 3. References

1. Alexandrescu, Andrei. "fbstring: A highly optimized string class", Facebook Engineering, 2012.
2. Stroustrup, Bjarne. *The C++ Programming Language*, 4th Edition (Memory Management).
