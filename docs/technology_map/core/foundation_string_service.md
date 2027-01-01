# Foundation: string_service.hpp

**Header:** [`include/slabflux/core/string_service.hpp`](../../../include/slabflux/core/string_service.hpp)

## 1. Theoretical & Hardware Foundation

`string_service` decouples string operations from memory ownership by operating on relocatable `fragmented_string` handles backed by an externally supplied `ChunkPool`:

1. **Small String Optimization (SSO) Fast Path**:
   - Strings up to `fragmented_string::SSO_CAPACITY` (48 bytes) are copied directly into `fs.sso_buffer` via `std::memcpy`, keeping `fs.head_idx == string_chunk::END_OF_CHAIN` and avoiding any pool interaction.
2. **Batch Allocation & Reclamation (`ChunkPoolWithBatch`)**:
   - When `ChunkPool` satisfies the C++20 `ChunkPoolWithBatch` concept (`make_batch` and `release_batch`), `assign()` and `clear()` process up to 64 `string_chunk*` pointers per batch transaction. This amortizes atomic CAS/interconnect overhead on shared MPMC pools compared to per-chunk `make()`/`free()` calls.
   - Pools that do not satisfy `ChunkPoolWithBatch` fall back to single-chunk `make()` and `free()`.
3. **Cache-Line-Sized Chunk Chaining**:
   - Strings exceeding 48 bytes transition to a linked list of 64-byte `string_chunk` slabs (`CAPACITY = 48` bytes per chunk) addressed by 32-bit pool indices (`get_index` / `get_by_index`).
   - `append()` fills any remaining space in the tail chunk before allocating new full chunks and a final tail chunk; `equals()`, `compare()`, and `starts_with()` traverse chunks directly without heap allocation.

## 2. Grounding in Codebase

- [`include/slabflux/core/string_service.hpp`](../../../include/slabflux/core/string_service.hpp):
  - `slabflux::core::ChunkPoolWithBatch`: C++20 concept requiring `make_batch(string_chunk**, size_t)` and `release_batch(string_chunk**, size_t)`.
  - `slabflux::core::string_service<ChunkPool>`:
    - `clear(fragmented_string&)`: Reclaims all chained `string_chunk`s (in batches of up to 64 when `ChunkPoolWithBatch` is satisfied) and resets `head_idx`, `total_length`, and `sso_size`.
    - `assign(fragmented_string&, std::string_view)`: Clears any existing chain, writes into `sso_buffer` if `len <= 48`, or allocates `full_chunks + (tail_bytes > 0 ? 1 : 0)` chunks.
    - `append(fragmented_string&, std::string_view)`: Appends in-place in SSO mode, promotes SSO to fragmented mode on overflow, fills tail chunk capacity, and appends new chunks.
    - `equals(const fragmented_string&, std::string_view)`, `extract_to_std_string(const fragmented_string&)`, `size()`, `empty()`, `make_batch()`, `release_batch()`.
    - `string_service::accessor`: Proxy type returned by `operator()` / `wrap()` providing `operator=`, `operator+=`, `operator==`/`!=`, `operator[]`, `at()`, `front()`, `back()`, `compare()`, `starts_with()`, and `operator<<`.
- [`include/slabflux/core/string_chunk.hpp`](../../../include/slabflux/core/string_chunk.hpp):
  - Defines `string_chunk` (`CAPACITY = 48`, `END_OF_CHAIN = 0xFFFFFFFF`) and `fragmented_string` (`SSO_CAPACITY = 48`).

## 3. References

1. Fraser, Keir. "Practical Lock-Freedom", University of Cambridge, 2004.
