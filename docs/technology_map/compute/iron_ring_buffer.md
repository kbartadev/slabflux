# SlabFlux Compute: Iron Ring Buffer ([`signal_backbone.hpp`](../../../include/slabflux/bridge/signal_backbone.hpp))

> **Header status:** `iron_ring_buffer` is defined as a template alias in [`include/slabflux/bridge/signal_backbone.hpp`](../../../include/slabflux/bridge/signal_backbone.hpp) (`namespace slabflux::conduit`), mapping `iron_ring_buffer<N, Size>` to `slabflux::bridge::signal_backbone<Size, N>`. A separate compute-layer variant, `simd_ring_buffer<Dim, ContextSize>`, is defined in [`include/slabflux/compute/simd_ring_buffer.hpp`](../../../include/slabflux/compute/simd_ring_buffer.hpp).

## Background & Purpose
- **Why It Exists (The Problem):** Dynamic ring buffers and naive circular queues incur heap allocations, integer modulo division (`%`) on every index wrap, and cache-line false sharing when cursors and ring slots share a 64-byte cache line.
- **What It Is For & Where It Fits:** `slabflux::conduit::iron_ring_buffer<N, Size>` (aliased to `slabflux::bridge::signal_backbone<Size, N>`) provides a fixed-capacity, power-of-two, 64-byte cache-line-aligned ring buffer for `simd_vector<Dim>` payloads with bitwise index masking, `_MM_HINT_T0` L1 prefetching, and `integrity_validator` checksums. Use it in the bridge/conduit layer (`tests/bridge/conduit_primitives_test.cpp`) for deterministic, zero-allocation signal history buffering.

## 1. Architectural Overview
`iron_ring_buffer` (`signal_backbone`) is a fixed-capacity, cache-line-aligned ring buffer for `simd_vector<Dim>` payloads. It eliminates modulo division through power-of-two bitmasking, provides L1 cache prefetching for upcoming slots, and exposes hardware-backed integrity checksum computation via `integrity_validator`.

## 2. Data Structures, Memory Layout & Alignment

### `template <size_t Dim> struct alignas(64) simd_vector`
64-byte-aligned vector container in `namespace slabflux::bridge`:
- `float data[Dim]`
- `static constexpr size_t size()`: Returns `Dim`.

### `template <size_t Dim, size_t ContextSize> class signal_backbone`
Cache-isolated ring buffer in `namespace slabflux::bridge`:
- `alignas(64) mutable std::array<simd_vector<Dim>, ContextSize> memory_ring`: Contiguous ring storage aligned to 64-byte cache lines.
- `alignas(64) mutable size_t head_index{0}`: Write cursor isolated on its own cache line.

### `iron_ring_buffer` Alias (`namespace slabflux::conduit`)
```cpp
template <size_t N, size_t Size>
using iron_ring_buffer = signal_backbone<Size, N>;
```
Note that the alias reverses the template parameter order: `N` specifies `ContextSize` and `Size` specifies `Dim`.

## 3. Algorithms, Concurrency & Invariants
- **Power-of-Two Capacity Invariant:** Enforced via `static_assert((ContextSize & (ContextSize - 1)) == 0, "ContextSize must be a power of 2.")`.
- **Single-Cycle Bitwise Wrapping (`process_signal`):** Writes `input` to `memory_ring[head_index & (ContextSize - 1)]`, advances `head_index = (head_index + 1) & (ContextSize - 1)`, and returns `input` wrapped in `std::optional<simd_vector<Dim>>`.
- **L1 Cache Prefetching (`prefetch_next`):** Issues `_mm_prefetch(reinterpret_cast<const char*>(&memory_ring[(head_index + 1) & (ContextSize - 1)]), _MM_HINT_T0)` to stage the next slot into L1 data cache.
- **Integrity Checksum (`compute_integrity`):** Delegates to `integrity_validator::compute_checksum(&data, sizeof(T))` and returns a `uint32_t`.

## 4. Public API & Usage

```cpp
namespace slabflux::bridge {

template <size_t Dim>
struct alignas(64) simd_vector {
    float data[Dim];
    static constexpr size_t size();
};

template <size_t Dim, size_t ContextSize>
class signal_backbone {
public:
    static_assert((ContextSize & (ContextSize - 1)) == 0, "ContextSize must be a power of 2.");
    alignas(64) mutable std::array<simd_vector<Dim>, ContextSize> memory_ring;
    alignas(64) mutable size_t head_index{0};

    template <typename T>
    SLAB_FORCE_INLINE uint32_t compute_integrity(const T& data) noexcept;

    SLAB_FORCE_INLINE void prefetch_next() const noexcept;
    SLAB_FORCE_INLINE std::optional<simd_vector<Dim>> process_signal(const simd_vector<Dim>& input) const noexcept;
};

} // namespace slabflux::bridge

namespace slabflux::conduit {

template <typename T>
inline uint32_t compute_integrity(const T& data) noexcept;

template <size_t N, size_t Size>
using iron_ring_buffer = bridge::signal_backbone<Size, N>;

} // namespace slabflux::conduit
```

## 5. Linked Headers & Related Docs
- **Header**: [`include/slabflux/bridge/signal_backbone.hpp`](../../../include/slabflux/bridge/signal_backbone.hpp)
- **Internal Dependencies**: [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/core/integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp), `<immintrin.h>`, `<array>`, `<optional>`
- **Related Docs**: [signal_multiplexer.md](./signal_multiplexer.md), [compute.index.md](./compute.index.md)
