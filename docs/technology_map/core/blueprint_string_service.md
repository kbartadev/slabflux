# Blueprint: string_service.hpp

**Header:** [`include/slabflux/core/string_service.hpp`](../../../include/slabflux/core/string_service.hpp)

## 1. Architectural Role
`string_service` is the stateless manipulation engine for `fragmented_string` handles. It decouples string operations (assignment, concatenation, comparison, and reclamation) from the underlying `ChunkPool` allocator, enabling zero-heap-allocation variable-length strings on the hot path.

## 2. Core Components & API Quick-Reference
- **`template<typename T> concept ChunkPoolWithBatch`** (`namespace slabflux::core`)
  - Satisfied when `T` provides `make_batch(string_chunk** out_ptrs, size_t count) -> std::convertible_to<size_t>` and `release_batch(string_chunk** ptrs, size_t count) -> void`.
- **`template<typename ChunkPool> class string_service`**
  - `explicit string_service(ChunkPool& p) noexcept`
  - **Lifecycle & Reclamation**:
    - `void clear(fragmented_string& fs) noexcept` — Synchronously walks `fs.head_idx` and returns chunks to `pool_` in batches of up to 64 via `release_batch` (if `ChunkPoolWithBatch`) or `pool_.free()`. Resets `total_length` and `sso_size` to `0`.
    - `size_t make_batch(string_chunk** out_ptrs, size_t count) noexcept` / `void release_batch(string_chunk** ptrs, size_t count) noexcept` — Proxies to `pool_`.
  - **Mutation & Query**:
    - `void assign(fragmented_string& fs, std::string_view sv)` — Uses `fs.sso_buffer` when `sv.length() <= fragmented_string::SSO_CAPACITY` (48 bytes); otherwise allocates a linked `string_chunk` chain (48 bytes `CAPACITY` per chunk) via `make_batch` or `make()`.
    - `void append(fragmented_string& fs, std::string_view sv)` — Appends in-place in SSO mode, promotes SSO to chunked mode on overflow, fills remaining tail chunk capacity, and allocates new chunks as needed.
    - `bool equals(const fragmented_string& fs, std::string_view sv) const noexcept` — Compares length then bytes across SSO buffer or chunk chain.
    - `std::string extract_to_std_string(const fragmented_string& fs) const` — Materializes a `std::string` (allocates; intended for cold/boundary paths).
    - `size_t size(const fragmented_string& fs) const noexcept` / `bool empty(const fragmented_string& fs) const noexcept`
  - **Proxy Accessor (`string_service::accessor`)**:
    - Obtained via `operator()(fragmented_string& fs) noexcept` or `wrap(fragmented_string& fs) noexcept`.
    - Provides `operator=`, `operator+=`, `operator==`, `operator!=`, `operator std::string()`, `clear()`, `size()`, `length()`, `empty()`, `operator[]`, `at()` (throws `std::out_of_range`), `front()`, `back()`, `compare(std::string_view)`, `starts_with(std::string_view)`, and `operator<<`.

## 3. Integration & Constraints
- **Chunk Layout**: Each `string_chunk` ([`string_chunk.hpp`](../../../include/slabflux/core/string_chunk.hpp)) is `alignas(64)` (64 bytes total, 48-byte `CAPACITY`, `uint32_t` index chaining with `END_OF_CHAIN = 0xFFFFFFFF`).
- **Allocator Coupling**: `string_service` does not own a pool or run background threads; callers must supply a `ChunkPool` (such as `string_matrix_pool` in [`global_string_pool.hpp`](../../../include/slabflux/core/global_string_pool.hpp)).
- **Header**: [`include/slabflux/core/string_service.hpp`](../../../include/slabflux/core/string_service.hpp).
