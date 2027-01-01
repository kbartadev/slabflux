# Foundation: smart_string.hpp

**Header:** [`include/slabflux/core/smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp)

## 1. Theoretical & Hardware Foundation

Heap-backed `std::string` incurs non-deterministic `malloc`/`free` latency and memory fragmentation on hot paths. `basic_smart_string` separates string lifetime management from storage allocation by wrapping a relocatable `fragmented_string` handle paired with a pooled `string_service<ChunkPool>`:

- **Small String Optimization (SSO) + Pooled Chunk Chaining:** Strings up to `fragmented_string::SSO_CAPACITY` (48 bytes) reside inline inside `fragmented_string::sso_buffer` with zero pool interaction. Longer strings are stored across fixed 64-byte `string_chunk` slabs (`CAPACITY = 48` payload bytes per chunk) linked by 32-bit pool indices (`next_chunk_idx`) rather than raw pointers.
- **Deterministic RAII Reclamation:** The wrapper delegates assignment, append, equality comparison, extraction, and destruction to `string_service<ChunkPool>`, ensuring pooled chunks are returned to `ChunkPool` deterministically when the `basic_smart_string` goes out of scope or is moved.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp) (with backing types in [`string_chunk.hpp`](../../../include/slabflux/core/string_chunk.hpp), [`string_service.hpp`](../../../include/slabflux/core/string_service.hpp), and [`global_string_pool.hpp`](../../../include/slabflux/core/global_string_pool.hpp))
- **Primary Template:** `slabflux::core::basic_smart_string<ChunkPool>`
  - **Members:** `string_service<ChunkPool>* svc_` and `fragmented_string fs_{}`.
  - **Lifecycle:** Default, `std::string_view`, and `const char*` constructors bind to `get_global_string_service()`; an explicit `(service_type& svc, std::string_view sv)` constructor binds to a caller-provided service. `~basic_smart_string()` calls `svc_->clear(fs_)`.
  - **Move & Copy:** Move construction/assignment transfers `fs_` and resets `other.fs_` (`head_idx = string_chunk::END_OF_CHAIN`, `total_length = 0`, `sso_size = 0`). Copy construction/assignment delegates to `svc_->assign(fs_, other.fs_)`.
  - **Operations:** `size()`, `length()`, `empty()`, `clear()`, `operator=` / `operator+=` / `operator==` / `operator!=` (for `std::string_view`, `std::string`, `const char*`, and `basic_smart_string`), `to_string()`, `operator std::string()`, and `operator<<`.
- **Alias:** `default_smart_string` (`[[deprecated]]` alias for `basic_smart_string<default_string_pool>`, recommending `smart_string<Cap>` from `global_string_pool.hpp` or `basic_smart_string<Pool>` directly).

## 3. References

1. Stroustrup, Bjarne. *The C++ Programming Language*, 4th Edition (Memory Management).
