# SlabFlux Compute: SIMD Ring Buffer ([`simd_ring_buffer.hpp`](../../../include/slabflux/compute/simd_ring_buffer.hpp))

## 1. Architectural Overview
Standard containers such as `std::deque` or `std::vector` introduce heap allocation jitter, pointer indirection, modulo division on ring wrap-around, and false sharing when mutable cursors share a 64-byte cache line with payload storage. In a single-writer vector pipeline, these overheads cause cache misses and non-deterministic latency.

Living in `slabflux::compute`, `simd_ring_buffer<Dim, ContextSize>` provides a zero-allocation, cache-line-isolated sliding history window of 32-byte-aligned `simd_vector<Dim>` elements, supporting constant-time ($O(1)$) bitwise-masked circular insertion (`push`) and historical backtracking (`peek_historical`). All storage is statically allocated inline inside `simd_ring_buffer<Dim, ContextSize>`, with physical data and mutable ring indices isolated onto separate 64-byte cache lines (`alignas(64)`) to prevent false sharing, and `push()` issuing a hardware L1 prefetch for the upcoming slot. Both `push()` and `peek_historical()` are `const noexcept` (using `mutable` state counters), allowing compute stages to perform bounded temporal lookback without dynamic allocation or cache-line contention.

## 2. Data Structures, Memory Layout & Alignment

### `template <size_t Dim> struct alignas(32) simd_vector`
Hardware-aligned vector signal (32-byte aligned for AVX2):
- `float data[Dim];` — Contiguous `Dim`-element single-precision vector.

### `template <size_t Dim, size_t ContextSize> struct alignas(64) simd_ring_buffer`
- **Compile-Time Constraint:**
  `static_assert((ContextSize & (ContextSize - 1)) == 0, "ContextSize must be a power of 2");`
  Enforces power-of-2 capacity so wrap-around indexing reduces to a single bitwise AND (`& (ContextSize - 1)`).
- **Cache-Line-Isolated Fields:**
  - `alignas(64) std::array<simd_vector<Dim>, ContextSize> memory_ring;` — Backing ring storage on its own cache line(s).
  - `alignas(64) mutable size_t head_index = 0;` — Write cursor, isolated on its own 64-byte cache line.
  - `alignas(64) mutable size_t active_elements = 0;` — Count of populated elements (saturating at `ContextSize`), isolated on its own 64-byte cache line.

## 3. Algorithms, Concurrency & Invariants
- **Prefetched $O(1)$ Push (`push`):**
  1. Computes `next_head = (current_head + 1) & (ContextSize - 1)`.
  2. Issues `_mm_prefetch` with `_MM_HINT_T0` on `&memory_ring[(next_head + 1) & (ContextSize - 1)]` to hide memory latency on the subsequent iteration.
  3. Writes `input` into `memory_ring[current_head]`.
  4. Increments `active_elements` branchlessly: `active_elements += (active_elements < ContextSize);`.
  5. Advances `head_index = next_head`.
  6. If the buffer was full (`SL_EXPECT_FALSE(active_elements == ContextSize)`), returns `memory_ring[next_head]` (the oldest overwritten/next slot); otherwise returns `std::nullopt`.
- **Constant-Time Backtracking (`peek_historical`):**
  Computes `index = (head_index - 1 - steps_back) & (ContextSize - 1)` and returns `memory_ring[index]` directly. Bounds checking (`steps_back < active_elements`) is intentionally omitted for hot-path performance; the caller must ensure `steps_back` is valid.
- **Concurrency:** Single-writer; `head_index` and `active_elements` are non-atomic `mutable size_t` members.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {

    template <size_t Dim>
    struct alignas(32) simd_vector {
        float data[Dim];
    };

    template <size_t Dim, size_t ContextSize>
    struct alignas(64) simd_ring_buffer {
        static_assert((ContextSize & (ContextSize - 1)) == 0, "ContextSize must be a power of 2");

        alignas(64) std::array<simd_vector<Dim>, ContextSize> memory_ring;
        alignas(64) mutable size_t head_index = 0;
        alignas(64) mutable size_t active_elements = 0;

        std::optional<simd_vector<Dim>> push(const simd_vector<Dim>& input) const noexcept;
        SLAB_FORCE_INLINE const simd_vector<Dim>& peek_historical(size_t steps_back) const noexcept;
    };

} // namespace slabflux::compute
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
