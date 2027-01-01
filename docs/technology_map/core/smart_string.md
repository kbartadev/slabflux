# SlabFlux Core: Smart String ([`smart_string.hpp`](../../../include/slabflux/core/smart_string.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard `std::string` triggers dynamic heap allocations whenever strings exceed its internal SSO threshold, causing allocator jitter, heap fragmentation, and unpredictable tail latency on hot paths. Writing directly against low-level chunked pool primitives (`fragmented_string` and `string_service<ChunkPool>`) is verbose and error-prone without RAII cleanup.
- **What It Is For & Where It Fits:** `slabflux::core::basic_smart_string<ChunkPool>` is an RAII, value-semantic string wrapper in `slabflux::core` over `fragmented_string` and `string_service<ChunkPool>` (defaulting to `get_global_string_service()`). It provides a familiar `std::string`-like API (construction, copy/move, append, comparison, `to_string()`) while delegating SSO and chunked pool storage to `ChunkPool`. Engineers use it (via `smart_string<Cap>`, `mpmc_smart_string<Cap>`, or `basic_smart_string<Pool>`) when string-handling code needs pool-backed, deterministic memory behavior with standard value semantics.

## 1. Architectural Overview
`slabflux::core::basic_smart_string<ChunkPool>` is a pool-backed string wrapper around `fragmented_string` and `string_service<ChunkPool>`. It provides a familiar `std::string`-like value interface (construction, copy/move, assignment, append, equality, and `std::string` conversion) while delegating all storage, Small String Optimization (SSO), and chunked pool allocation to an underlying `string_service<ChunkPool>`.

By default, constructors that do not take an explicit `service_type&` bind to `get_global_string_service()`.

## 2. Data Structures, Memory Layout & Alignment
```cpp
template<typename ChunkPool>
class basic_smart_string {
    using service_type = string_service<ChunkPool>;

    service_type* svc_;
    fragmented_string fs_{};
    ...
};

using default_smart_string [[deprecated(...)]] =
    basic_smart_string<default_string_pool>;
```

- `svc_`: Non-owning pointer to the `string_service<ChunkPool>` responsible for managing `fs_`.
- `fs_`: Value-initialized `fragmented_string` handle holding the inline SSO buffer / chunk chain head (`head_idx`), `total_length`, and `sso_size`.
- `default_smart_string`: Deprecated alias for `basic_smart_string<default_string_pool>` (callers are directed to `smart_string<Cap>` / `mpmc_smart_string<Cap>` in `global_string_pool.hpp` or `basic_smart_string<Pool>` directly).

## 3. Algorithms, Concurrency & Invariants
- **Service Delegation**: All mutating and comparison operations (`assign`, `append`, `clear`, `equals`, `extract_to_std_string`) forward directly to `svc_`.
- **RAII Cleanup**: The destructor calls `svc_->clear(fs_)` to return any allocated chunks back to `ChunkPool`.
- **Move Semantics**:
  - Move construction and move assignment transfer `svc_` and `fs_` from `other`, then reset `other.fs_` to an empty state (`head_idx = string_chunk::END_OF_CHAIN`, `total_length = 0`, `sso_size = 0`) so `other`'s destructor does not double-free chunks.
  - Move assignment first calls `svc_->clear(fs_)` on `*this` (guarded by `this != &other`).
- **Copy Semantics**:
  - Copy construction binds `svc_(other.svc_)` and deep-copies via `svc_->assign(fs_, other.fs_)`.
  - Copy assignment (guarded by `this != &other`) copies `other.fs_` into `fs_` using `svc_->assign(fs_, other.fs_)`.
- **Zero-Allocation Queries**: `size()`, `length()`, and `empty()` read `fs_.total_length` directly in O(1) without touching `svc_`.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    template<typename ChunkPool>
    class basic_smart_string {
    public:
        basic_smart_string() noexcept;
        basic_smart_string(std::string_view sv);
        basic_smart_string(const char* str);
        basic_smart_string(service_type& svc, std::string_view sv);
        ~basic_smart_string();

        basic_smart_string(basic_smart_string&& other) noexcept;
        basic_smart_string& operator=(basic_smart_string&& other) noexcept;
        basic_smart_string(const basic_smart_string& other);
        basic_smart_string& operator=(const basic_smart_string& other);

        [[nodiscard]] size_t size() const noexcept;
        [[nodiscard]] size_t length() const noexcept;
        [[nodiscard]] bool empty() const noexcept;
        void clear();

        basic_smart_string& operator=(std::string_view sv);
        basic_smart_string& operator=(const std::string& str);
        basic_smart_string& operator=(const char* str);

        basic_smart_string& operator+=(std::string_view sv);
        basic_smart_string& operator+=(const std::string& str);
        basic_smart_string& operator+=(const char* str);
        basic_smart_string& operator+=(const basic_smart_string& other);

        [[nodiscard]] bool operator==(std::string_view sv) const noexcept;
        [[nodiscard]] bool operator==(const std::string& str) const noexcept;
        [[nodiscard]] bool operator==(const char* str) const noexcept;
        [[nodiscard]] bool operator==(const basic_smart_string& other) const noexcept;

        [[nodiscard]] bool operator!=(std::string_view sv) const noexcept;
        [[nodiscard]] bool operator!=(const basic_smart_string& other) const noexcept;

        [[nodiscard]] std::string to_string() const;
        operator std::string() const;

        friend std::ostream& operator<<(std::ostream& os, const basic_smart_string& ss);
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/string_chunk.hpp`](../../../include/slabflux/core/string_chunk.hpp)
- [`slabflux/core/string_service.hpp`](../../../include/slabflux/core/string_service.hpp)
- [`slabflux/core/global_string_pool.hpp`](../../../include/slabflux/core/global_string_pool.hpp)
