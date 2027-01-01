# Blueprint: Text Representation Architecture

## 1. Architectural Role
The string subsystem replaces `std::string` on the hot path to eliminate unpredictable heap allocations and allocator fragmentation. It provides two deterministic strategies: compile-time bounded fixed arrays (`fixed_string`) for POD event layouts, and a Small String Optimization (SSO) + lock-free chunk pool facade (`basic_smart_string` / `string_matrix_pool`) for variable-length text.

## 2. Core Components & API Quick-Reference
- **`template <uint32_t Capacity> struct fixed_string`** ([`fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp))
  - Embeds `char data_[Capacity + 1]` and `uint32_t length_{0}` (`static_assert(Capacity > 0)`).
  - Key methods: `assign(std::string_view)`, `clear()`, `view()`, `c_str()`, `size()`, `empty()`, `operator==`, `operator<<`.
  - Truncates inputs exceeding `Capacity` and guarantees null-termination.
- **`string_chunk` & `fragmented_string`** ([`string_chunk.hpp`](../../../include/slabflux/core/string_chunk.hpp))
  - `struct alignas(64) string_chunk`: 64-byte cache-line-aligned slab (`CAPACITY = 48` bytes payload, `next_chunk_idx`, `used_size`, `END_OF_CHAIN = 0xFFFFFFFF`).
  - `struct fragmented_string`: Event-embeddable handle with `SSO_CAPACITY = 48` (`char sso_buffer[48]`, `head_idx`, `total_length`, `sso_size`).
- **`template <std::size_t Capacity = 65536, string_concurrency Mode = string_concurrency::mpmc> class string_matrix_pool`** ([`global_string_pool.hpp`](../../../include/slabflux/core/global_string_pool.hpp))
  - `enum class string_concurrency { spsc, mpmc }`: `spsc` uses a non-atomic `local_head_`; `mpmc` uses a 64-bit versioned `free_head_` with ABA counter and exponential `_mm_pause()` backoff.
  - Key methods: `initialize(uint32_t max_chunks = Capacity)`, `ensure_init()`, `make_raw()` / `make()`, `make_batch(string_chunk**, size_t)`, `release(string_chunk*)` / `free(string_chunk*)`, `release_batch(string_chunk**, size_t)`, `get_index()`, `get_by_index()`, `get_by_index_const()`.
  - Aliases & singletons: `mpmc_matrix_pool<Cap>`, `spsc_matrix_pool<Cap>`, `default_string_pool` (`mpmc_matrix_pool<65536>`), `get_global_string_pool()`, `get_global_string_service()`, `init_global_string_pool(uint32_t capacity)`, `spsc_smart_string<Cap>`, `mpmc_smart_string<Cap>`, `smart_string<Cap>`.
- **`template <typename ChunkPool> class basic_smart_string`** ([`smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp))
  - RAII wrapper pairing `string_service<ChunkPool>*` with `fragmented_string` (destructor calls `svc_->clear(fs_)`).
  - Defaults to `get_global_string_service()` or accepts a custom `service_type&`.
  - Key methods: `size()`, `length()`, `empty()`, `clear()`, `operator=`, `operator+=`, `operator==`, `operator!=`, `to_string()`, `operator std::string()`, `operator<<`. (`default_smart_string` is deprecated.)

## 3. Integration & Constraints
- **SSO Threshold**: Payloads `<= 48` bytes (`fragmented_string::SSO_CAPACITY`) stay inline in `sso_buffer`; longer payloads chain 48-byte `string_chunk` slabs from the pool.
- **Physical Residency**: On Linux, `string_matrix_pool::initialize()` allocates via `mmap` with `MAP_HUGETLB | MAP_HUGE_2MB | MAP_POPULATE | MAP_LOCKED`, falling back to standard locked pages and then unlocked `MAP_POPULATE` pages, and applies `madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)` + `mlock`. On Windows, it uses `VirtualAlloc` / `VirtualFree`.
- **Headers**: [`fixed_string.hpp`](../../../include/slabflux/core/fixed_string.hpp), [`global_string_pool.hpp`](../../../include/slabflux/core/global_string_pool.hpp), [`smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp), [`string_service.hpp`](../../../include/slabflux/core/string_service.hpp), [`string_chunk.hpp`](../../../include/slabflux/core/string_chunk.hpp).
