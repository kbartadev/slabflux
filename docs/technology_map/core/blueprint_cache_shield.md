# Blueprint: cache_shield.hpp

**Header:** [`include/slabflux/core/cache_shield.hpp`](../../../include/slabflux/core/cache_shield.hpp)

## 1. Architectural Role
`cache_shield` prevents false sharing across concurrent threads by wrapping an arbitrary value `T` and padding it to an exact multiple of the target cache-line size (64 bytes by default). It pairs with the `ArchitectureAligned` concept to enforce cache-line alignment and size invariants at compile time.

## 2. Core Components & API Quick-Reference
- **`slabflux::core::ArchitectureAligned<T, Align = 64>`** (C++20 `concept`):
  - `(sizeof(T) % Align == 0) && (alignof(T) >= Align)`
- **`slabflux::core::cache_shield<T, CacheLineSize = 64>`** (`struct alignas(CacheLineSize)`):
  - `T data;` — Public wrapped value.
  - Private tail padding: `static constexpr size_t shielded_size = ((sizeof(T) + CacheLineSize - 1) / CacheLineSize) * CacheLineSize;` and `std::byte tail_padding_[shielded_size - sizeof(T)];`.
  - Compile-time self-check in header: `static_assert(ArchitectureAligned<cache_shield<size_t>>);`.

## 3. Integration & Constraints
- **Padding Edge Case**: When `sizeof(T)` is already an exact multiple of `CacheLineSize`, `shielded_size - sizeof(T)` evaluates to `0`, declaring a zero-length `std::byte` array (`tail_padding_[0]`), which relies on compiler support for zero-size arrays.
- **Header & Related Docs**:
  - Header: [`include/slabflux/core/cache_shield.hpp`](../../../include/slabflux/core/cache_shield.hpp)
  - Component & Related: [`cache_shield.md`](cache_shield.md), [`blueprint_hot_path_alignment.md`](blueprint_hot_path_alignment.md)
