# Blueprint: Static & Smart String Representation Architecture

## 1. Architectural Role
This header group provides deterministic, heap-free string primitives for hot-path event payloads and message processing, replacing `std::string` with compile-time fixed buffers (`fixed_string`), an SSO + chunked storage service (`string_service`), and an RAII handle (`basic_smart_string`).

## 2. Core Components & API Quick-Reference
- **[`fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp)**:
  - `template <uint32_t Capacity> struct fixed_string`: Embeds `char data_[Capacity + 1]` and `uint32_t length_{0}` (`Capacity > 0`).
  - Provides `constexpr` construction from string literals or `std::string_view`, `assign()`, `clear()`, `view()`, `c_str()`, `size()`, `empty()`, `operator==`, and `operator<<`.
- **[`string_service.hpp`](../../../include/slabflux/core/string_service.hpp)**:
  - `concept ChunkPoolWithBatch<T>`: Requires `make_batch(string_chunk**, size_t)` and `release_batch(string_chunk**, size_t)`.
  - `template <typename ChunkPool> class string_service`: Operates on `fragmented_string` handles using a `ChunkPool&` backing store (`clear`, `assign`, `append`, `equals`, `extract_to_std_string`, `make_batch`, `release_batch`).
  - Stores payloads `<= 48` bytes (`fragmented_string::SSO_CAPACITY`) in `sso_buffer`; longer strings spill into linked `string_chunk` slabs (48-byte `CAPACITY` per 64-byte `alignas(64)` chunk).
  - Exposes `accessor` via `operator()(fragmented_string&)` / `wrap(fragmented_string&)` with `operator[]`, `at()`, `front()`, `back()`, `compare()`, `starts_with()`, `operator=`, `operator+=`, `operator==`, `operator!=`.
- **[`smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp)**:
  - `template <typename ChunkPool> class basic_smart_string`: RAII owner of a `fragmented_string` bound to `string_service<ChunkPool>*` (defaults to `get_global_string_service()`).
  - Reclaims chunk chains in `~basic_smart_string()` via `svc_->clear(fs_)`. Supports copy/move, `=`, `+=`, `==`, `!=`, `to_string()`, and `operator std::string()`.

## 3. Integration & Constraints
- **Ownership**: `string_service` is non-owning over `fragmented_string` handles; `basic_smart_string` provides RAII lifetime management.
- **Pool Exhaustion**: If `ChunkPool` returns `nullptr` during `assign` or `append`, writes stop at the last acquired chunk without throwing.
- **Headers**: [`fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp), [`smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp), [`string_service.hpp`](../../../include/slabflux/core/string_service.hpp).
