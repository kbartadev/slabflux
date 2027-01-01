# SlabFlux Core: Cache Shield ([`cache_shield.hpp`](../../../include/slabflux/core/cache_shield.hpp), [`hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp))

## 1. Architectural Overview
When independent variables or per-thread counters are placed adjacently in memory without explicit size rounding, multiple cores writing to distinct fields that happen to reside on the same 64-byte hardware cache line trigger false sharing—causing continuous MESI cache-line invalidations and severe multi-core throughput degradation.

`slabflux::core::cache_shield` and `slabflux::core::ArchitectureAligned` in namespace `slabflux::core` enforce automatic cache-line isolation for arbitrary data structures. By wrapping a payload `T`, aligning it to `CacheLineSize` (default 64 bytes), and padding its total footprint to an exact multiple of `CacheLineSize` at compile time, `cache_shield` eliminates false sharing across CPU cores without manual tail-padding arithmetic. As a foundational core primitive with no internal dependencies, it is used across concurrent structures to isolate hot per-core, per-producer, or adjacent concurrently mutated fields.

## 2. Data Structures, Memory Layout & Alignment

### `ArchitectureAligned<T, Align = 64>` (Concept)
```cpp
template <typename T, size_t Align = 64>
concept ArchitectureAligned = (sizeof(T) % Align == 0) && (alignof(T) >= Align);
```
Requires `T` to have both a byte size that is an exact multiple of `Align` and an alignment of at least `Align` bytes.

### `cache_shield<T, CacheLineSize = 64>`
Declared as `template<typename T, size_t CacheLineSize = 64> struct alignas(CacheLineSize) cache_shield`.

| Member | Type | Visibility | Description |
| :--- | :--- | :--- | :--- |
| `data` | `T` | `public` | Wrapped payload instance. |
| `shielded_size` | `static constexpr size_t` | `private` | `((sizeof(T) + CacheLineSize - 1) / CacheLineSize) * CacheLineSize`. |
| `tail_padding_` | `std::byte[shielded_size - sizeof(T)]` | `private` | Tail padding bytes ensuring `sizeof(cache_shield<T, CacheLineSize>) == shielded_size`. |

### Compile-Time Constraints (`static_assert`)
- `static_assert(ArchitectureAligned<cache_shield<size_t>>);` validates that `cache_shield` satisfies the `ArchitectureAligned` contract at compile time.
- Note: When `sizeof(T)` is already an exact multiple of `CacheLineSize`, `shielded_size - sizeof(T)` evaluates to `0`, which relies on compiler support for zero-length arrays (`std::byte[0]`) or non-exact-multiple `T` sizes.

## 3. Algorithms, Concurrency & Invariants
- **False Sharing Prevention**: Aligning each wrapped object to `CacheLineSize` (64 bytes on x86-64) and rounding its total size up to `shielded_size` guarantees that adjacent instances or neighboring struct members do not share a hardware cache line, preventing MESI invalidation traffic across cores.
- **Zero Runtime Overhead**: All sizing and alignment calculations are evaluated at compile time; accessing `shield.data` incurs zero indirection.

## 4. Public API & Signatures

```cpp
namespace slabflux::core {
    template <typename T, size_t Align = 64>
    concept ArchitectureAligned = (sizeof(T) % Align == 0) && (alignof(T) >= Align);

    template<typename T, size_t CacheLineSize = 64>
    struct alignas(CacheLineSize) cache_shield {
        T data;
    };
}
```

## 5. Internal Dependencies
None. (Includes only standard headers `<cstddef>` and `<concepts>`.)
