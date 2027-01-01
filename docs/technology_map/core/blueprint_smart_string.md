# Blueprint: smart_string.hpp

**Header:** [`include/slabflux/core/smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp)

## 1. Architectural Role
Provides a pool-backed, RAII string wrapper (`basic_smart_string<ChunkPool>`) that delegates storage, concatenation, comparison, and reclamation to `string_service<ChunkPool>` over a `fragmented_string` handle, avoiding standard heap allocations on the hot path.

## 2. Core Components & API Quick-Reference
- **Class `basic_smart_string<ChunkPool>`** (`namespace slabflux::core`):
  - **Constructors**:
    - `basic_smart_string() noexcept`, `basic_smart_string(std::string_view sv)`, `basic_smart_string(const char* str)` — Bind to `get_global_string_service()`.
    - `basic_smart_string(service_type& svc, std::string_view sv)` — Binds to a caller-supplied `string_service<ChunkPool>`.
  - **Lifecycle**: Destructor calls `svc_->clear(fs_)`. Supports both copy and move semantics (move resets `other.fs_.head_idx = string_chunk::END_OF_CHAIN`, `total_length = 0`, `sso_size = 0`).
  - **Capacity & Mutation**: `size()`, `length()`, `empty()`, `clear()`, `operator=` (`std::string_view`, `const std::string&`, `const char*`), `operator+=` (`std::string_view`, `const std::string&`, `const char*`, `const basic_smart_string&`).
  - **Comparison & Conversion**: `operator==` / `operator!=`, `to_string()`, `operator std::string()`, `operator<<`.
- **Deprecated Alias**:
  - `default_smart_string` (`basic_smart_string<default_string_pool>`) — Deprecated in favor of `smart_string<Cap>` (`mpmc_smart_string<Cap>` in `global_string_pool.hpp`) or `basic_smart_string<Pool>`.

## 3. Integration & Constraints
- **Service Lifetime**: `svc_` must outlive the `basic_smart_string` instance because `~basic_smart_string()` calls `svc_->clear(fs_)`.
- **Header**: [`include/slabflux/core/smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp)
