# SlabFlux Core: String Service ([`string_service.hpp`](../../../include/slabflux/core/string_service.hpp))

## 1. Architectural Overview
`string_service` (in `namespace slabflux::core`) is a zero-heap-allocation string management engine operating over [`fragmented_string`](../../../include/slabflux/core/string_chunk.hpp) handles and a caller-supplied `ChunkPool`. Standard `std::string` operations (`=`, `+=`, resizing) trigger heap allocations, buffer reallocations, and per-node allocator calls that stall hot-path threads and contend on global allocator locks, while naive one-at-a-time chunk allocation and deallocation create excessive pool and interconnect contention on long strings.

To avoid both bottlenecks, `string_service` stores short strings inline via Small String Optimization (SSO) up to `48` bytes and spills longer strings into index-linked 64-byte `string_chunk` slabs, using batched allocation and reclamation (up to 64 chunks per batch) whenever the `ChunkPool` satisfies the C++20 `ChunkPoolWithBatch` concept. It sits between user-facing wrappers such as `smart_string` ([`smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp)) and the underlying [`string_chunk`](./string_chunk.md) slab pool, providing `std::string`-like `accessor` operations for assigning, appending, comparing, or extracting `fragmented_string` payloads backed by a specific slab pool.

## 2. Data Structures, Memory Layout & Alignment
- `template<typename T> concept ChunkPoolWithBatch`: Requires `p.make_batch(out_ptrs, count)` (convertible to `size_t`) and `p.release_batch(out_ptrs, count)` (returning `void`) for `string_chunk** out_ptrs` and `size_t count`.
- `template<typename ChunkPool> class string_service`:
  - `ChunkPool& pool_`: Non-owning reference to the backing slab pool.
- `struct string_service::accessor`:
  - `string_service& svc`: Reference to the parent service.
  - `fragmented_string& fs`: Reference to the target `fragmented_string`.
  - Provides `std::string`-compatible assignment (`=`), concatenation (`+=`), equality (`==`, `!=`), indexing (`[]`, `at`), `front()`, `back()`, `compare()`, `starts_with()`, `size()`, `length()`, `empty()`, `clear()`, `operator std::string()`, and `operator<<`.

## 3. Algorithms, Concurrency & Invariants
- **Clear / Batch Reclamation (`clear`)**:
  - Resets `fs.head_idx = string_chunk::END_OF_CHAIN` up front.
  - If `ChunkPoolWithBatch<ChunkPool>`, gathers up to `64` chunk pointers into a stack array `string_chunk* batch[64]` and flushes via `pool_.release_batch(...)`. Otherwise, frees chunks individually via `pool_.free(chunk)`.
  - Resets `fs.total_length = 0` and `fs.sso_size = 0`.
- **Assignment (`assign`)**:
  - Clears any existing chunk chain if `fs.head_idx != string_chunk::END_OF_CHAIN`.
  - Empty input sets `sso_size = 0`, `total_length = 0`, `head_idx = END_OF_CHAIN`.
  - **Fast Path (SSO)**: If `len <= fragmented_string::SSO_CAPACITY` (`48`), copies directly into `fs.sso_buffer` via `std::memcpy`.
  - **Chunked Path**: Pre-computes `full_chunks = len / CAPACITY` and `tail_bytes = len % CAPACITY`. Allocates chunks in batches of up to `64` (via `make_batch` if `ChunkPoolWithBatch`, else `pool_.make()`), copying `CAPACITY` or `tail_bytes` per chunk and linking `next_chunk_idx`. Stops early if the pool returns `0` / `nullptr`, setting `fs.total_length` to actual `bytes_written`.
- **Concatenation (`append`)**:
  - **Pure SSO**: Appends directly to `fs.sso_buffer` when `head_idx == END_OF_CHAIN` and `sso_size + sv.length() <= SSO_CAPACITY`.
  - **SSO-to-Chunked Spill**: If `head_idx == END_OF_CHAIN && sso_size > 0`, copies `sso_buffer` to a stack `temp` buffer, resets `fs`, and calls `assign()` to migrate existing bytes into chunks before appending.
  - **Tail Fill & Append**: Walks `head_idx` to the last chunk, fills any remaining space (`CAPACITY - last_chunk->used_size`), and allocates additional full/tail chunks via `pool_.make()`.
- **Comparison & Extraction**:
  - `equals()` checks `total_length == sv.length()` first, then compares `sso_buffer` or walks chunks with `std::memcmp`.
  - `extract_to_std_string()` reserves `fs.total_length` once and appends from `sso_buffer` or the chunk chain.
  - `accessor::compare()` and `accessor::starts_with()` perform zero-allocation lexicographical/prefix traversal across chunks.
  - `accessor::at(pos)` throws `std::out_of_range` if `pos >= svc.size(fs)`; `operator[]` returns `'\0'` on out-of-bounds chunk traversal.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    template<typename T>
    concept ChunkPoolWithBatch = requires(T p, string_chunk** out_ptrs, size_t count) {
        { p.make_batch(out_ptrs, count) } -> std::convertible_to<size_t>;
        { p.release_batch(out_ptrs, count) } -> std::same_as<void>;
    };

    template<typename ChunkPool>
    class string_service {
    public:
        explicit string_service(ChunkPool& p) noexcept;

        void clear(fragmented_string& fs) noexcept;
        [[nodiscard]] size_t size(const fragmented_string& fs) const noexcept;
        [[nodiscard]] bool empty(const fragmented_string& fs) const noexcept;

        size_t make_batch(string_chunk** out_ptrs, size_t count) noexcept;
        void release_batch(string_chunk** ptrs, size_t count) noexcept;

        void assign(fragmented_string& fs, std::string_view sv);
        void append(fragmented_string& fs, std::string_view sv);
        [[nodiscard]] bool equals(const fragmented_string& fs, std::string_view sv) const noexcept;
        [[nodiscard]] std::string extract_to_std_string(const fragmented_string& fs) const;

        struct accessor { /* operator=, operator+=, operator==, operator!=, operator std::string, clear, size, empty, length, operator[], at, front, back, compare, starts_with, operator<< */ };

        accessor operator()(fragmented_string& fs) noexcept;
        accessor wrap(fragmented_string& fs) noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/string_chunk.hpp`](../../../include/slabflux/core/string_chunk.hpp) *(included as `"string_chunk.hpp"`)*
