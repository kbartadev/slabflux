# SlabFlux Compute: AVX-512 Search Backend ([`simd_engine.hpp`](../../../include/slabflux/compute/simd_engine.hpp))

> **Header status:** No standalone `avx512_search_backend.hpp` file exists in `include/`. `avx512_search_backend` is defined in [`include/slabflux/compute/simd_engine.hpp`](../../../include/slabflux/compute/simd_engine.hpp) (and forward-declared in [`include/slabflux/compute/divergence_analyzer.hpp`](../../../include/slabflux/compute/divergence_analyzer.hpp)) under `namespace slabflux::compute`.

## Background & Purpose
- **Why It Exists (The Problem):** Standard associative containers (`std::unordered_map`, `std::map`) and scalar linear scans suffer from heap allocations, pointer-chasing cache misses, and branch mispredictions during key lookup and bulk state clearing.
- **What It Is For & Where It Fits:** `avx512_search_backend<T, Capacity>` provides a 4096-byte page-aligned, contiguous state array consumed by `branchless_engine` (`simd_engine.hpp`) and inspected by `divergence_analyzer`. Use it when you need 8-way AVX-512 64-bit key lookup (`find_index_avx512`), 64-byte SIMD segment zeroing (`clear_segment`), and `mesh::origin_reset_event` handling without heap allocation or scalar branching.

## 1. Architectural Overview
`avx512_search_backend<T, Capacity>` is a page-aligned (`alignas(4096)`), contiguous state block designed for vectorized 8-way 64-bit key lookup and deterministic segment zeroing using AVX-512 intrinsics. It also implements the `on_event`, `on_tick`, and `generate_response` interface consumed by `branchless_engine`.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename T, size_t Capacity> struct alignas(4096) avx512_search_backend`
4096-byte page-aligned storage block:
- `using value_type = T`
- `static constexpr size_t capacity = Capacity`
- `T elements[Capacity]`: Contiguous element array; `Capacity` must be a multiple of 8 (`static_assert(Capacity % 8 == 0)`).

## 3. Algorithms, Concurrency & Invariants
- **8-Way AVX-512 Key Lookup (`find_index_avx512`):**
  1. Broadcasts `target_key` into a 512-bit register via `_mm512_set1_epi64(target_key)` and casts `elements` to `const uint64_t*`.
  2. Iterates in steps of 8 using `SLAB_FLAT_PATH` (full loop unrolling, vectorization/interleaving disabled).
  3. Prefetches the next 64-byte cache line via `_mm_prefetch(&keys[i + 8], _MM_HINT_T0)`.
  4. Loads 8 `uint64_t` keys with `_mm512_load_si512` and compares them against `v_target` with `_mm512_cmpeq_epi64_mask`, producing an 8-bit `__mmask8`.
  5. If `mask != 0` (hinted `SL_EXPECT_FALSE`), returns `i + __builtin_ctz(mask)`; otherwise returns `-1`.
- **AVX-512 Segment Zeroing (`clear_segment`):**
  - Zeroes `count * sizeof(T)` bytes starting at `elements[start]` using 64-byte `_mm512_storeu_si512` stores of `_mm512_setzero_si512()`, followed by a byte-wise scalar tail loop.
- **Node Reset Handling (`on_event`):**
  - Constrained overload for `mesh::origin_reset_event` partitions `Capacity` by `mesh::MAX_CLUSTER_NODES` and calls `clear_segment(ev->origin_node_id * segment, segment)` when `start < Capacity`.

## 4. Public API & Usage

```cpp
namespace slabflux::compute {

template<typename T, size_t Capacity>
struct alignas(4096) avx512_search_backend {
    using value_type = T;
    static constexpr size_t capacity = Capacity;
    static_assert(Capacity % 8 == 0, "Capacity must be a multiple of 8 for AVX-512");

    T elements[Capacity];

    SLAB_HOT void clear_segment(size_t start, size_t count) noexcept;

    template <typename EventType>
    requires std::is_same_v<EventType, mesh::origin_reset_event>
    SLAB_HOT void on_event(const EventType* ev, uint64_t lsn) noexcept;

    template<typename EventType>
    requires (!std::is_same_v<EventType, mesh::origin_reset_event>)
    SLAB_HOT void on_event(const EventType* ev, uint64_t lsn) noexcept;

    SLAB_HOT void on_tick(const sys::tick_event* tick, uint64_t lsn) noexcept;
    SLAB_HOT const T* generate_response() const noexcept;
    SLAB_HOT int find_index_avx512(uint64_t target_key) const noexcept;
};

} // namespace slabflux::compute
```

## 5. Linked Headers & Related Docs
- **Header**: [`include/slabflux/compute/simd_engine.hpp`](../../../include/slabflux/compute/simd_engine.hpp)
- **Internal Dependencies**: [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/compute/path_guard.hpp`](../../../include/slabflux/compute/path_guard.hpp), [`include/slabflux/compute/temporal_guard.hpp`](../../../include/slabflux/compute/temporal_guard.hpp), [`include/slabflux/sys/tick_event.hpp`](../../../include/slabflux/sys/tick_event.hpp), [`include/slabflux/mesh/causal_mesh.hpp`](../../../include/slabflux/mesh/causal_mesh.hpp), `<immintrin.h>`, `<nmmintrin.h>`
- **Related Docs**: [path_budget.md](./path_budget.md), [compute.index.md](./compute.index.md)
