# SlabFlux Core: Physics & Cache Sovereignty ([`physics.hpp`](../../../include/slabflux/core/physics.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

Standard memory movement via `std::memcpy` pulls destination cache lines through the L1/L2/L3 cache hierarchy (Read-For-Ownership). When writing write-once or cold streaming payloads, this evicts active hot-path working sets from L1 cache and causes latency spikes.

`physics.hpp` provides `non_temporal_stream` for AVX-512/AVX2 cache-bypassing streaming stores via CPU Write-Combining Buffers (WCB) with `_mm_sfence()` and `std::memcpy` fallback for unaligned remainders, alongside `root_strategy` as a universal C++20 `requires`-probe fallback for event/context dispatch. Engineers should use `non_temporal_stream` when copying `POD` data into memory that will not be read immediately on the producing core, preserving L1/L2 cache residency for hot state.

## 2. Data Structures, Memory Layout & Alignment
- **`struct root_strategy`**: Empty fallback strategy satisfying C++20 `requires`-clause probes for event/context handlers.
- **`class non_temporal_stream`**: Stateless static utility class operating on `std::span` views of `POD`-constrained types.
- **Compile-Time Constraints**:
  - `write` and `write_one` require `T` to satisfy the `POD` concept (from `hot_path_alignment.hpp`).
  - `static_assert(sizeof(T) > 0, "Cannot non-temporally write zero-sized types.");`

## 3. Algorithms, Concurrency & Invariants
- **Non-Temporal Streaming (`non_temporal_stream::write`)**:
  1. Computes `num_elements = std::min(source.size(), destination.size())` and returns immediately if `0`.
  2. **AVX-512 Path (`__AVX512F__`)**: Checks 64-byte destination alignment `(reinterpret_cast<uintptr_t>(dst_bytes) & 63) == 0` to prevent General Protection Faults, then streams 64-byte chunks with `_mm512_stream_si512` and `_mm512_loadu_si512`.
  3. **AVX2 Path (`__AVX2__`)**: Checks 32-byte alignment of `dst_bytes + offset` (`& 31 == 0`) to prevent General Protection Faults, then streams 32-byte chunks with `_mm256_stream_si256` and `_mm256_loadu_si256`.
  4. **Remainder / Unaligned Fallback**: Copies any remaining or unaligned bytes (`offset < total_bytes`) via `std::memcpy`.
  5. **Memory Visibility Fence**: Concludes with `_mm_sfence()` to drain the Write-Combining Buffers and make all streaming stores globally visible.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    struct root_strategy {
        template <typename E, typename C>
        SLAB_FORCE_INLINE void on(E&, C&);
    };

    class non_temporal_stream {
    public:
        template <POD T>
        SLAB_FORCE_INLINE static void write(std::span<const T> source,
                                            std::span<T> destination) noexcept;

        template <POD T>
        SLAB_FORCE_INLINE static void write_one(const T& source_val,
                                                T& destination_val) noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
