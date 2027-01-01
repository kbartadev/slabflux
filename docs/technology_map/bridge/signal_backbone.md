# SlabFlux Bridge: Signal Backbone ([`slabflux/bridge/signal_backbone.hpp`](../../../include/slabflux/bridge/signal_backbone.hpp))

## 1. Architectural Overview
Standard `std::vector` or heap-backed ring buffers introduce dynamic allocation, pointer chasing, modulo (`%`) division latency, and false sharing between the write cursor and the element array, while unaligned float arrays inhibit SIMD vectorization.

`signal_backbone.hpp` addresses these bottlenecks by providing the low-level `simd_vector<Dim>` and `signal_backbone<Dim, ContextSize>` (aliased as `slabflux::conduit::iron_ring_buffer`) primitives in the SlabFlux Labs bridge layer. It serves as the foundational dependency for `conduit_primitives.hpp` and single-writer hot-path signal pipelines, supplying 64-byte cache-aligned storage, explicit cache warming, and `integrity_validator` checksumming.

- **Namespaces**: `slabflux::bridge` (primary implementation, importing `slabflux::core`), with a compatibility alias namespace `slabflux::conduit`.
- **Execution & Memory Model**: Zero-allocation, stack/arena-resident fixed-size ring buffer (`std::array<simd_vector<Dim>, ContextSize>`) with power-of-2 bitmask indexing (`& (ContextSize - 1)`), explicit L1 cache prefetching (`_mm_prefetch` with `_MM_HINT_T0`), and forced inlining (`SLAB_FORCE_INLINE`).
- **Concurrency Model**: Single-writer / non-atomic `mutable` ring state (`memory_ring` and `head_index`), designed for deterministic single-thread or externally synchronized hot-path execution.

## 2. Data Structures, Memory Layout & Alignment

### `simd_vector<size_t Dim>`
Hardware-agnostic, cache-line-aligned SIMD vector wrapper:
- `alignas(64)` struct alignment.
- `float data[Dim]` — contiguous floating-point lane storage.
- `static constexpr size_t size()` — returns `Dim`.

### `signal_backbone<size_t Dim, size_t ContextSize>`
High-frequency signal processing ring buffer:
- **Compile-time constraint**: `static_assert((ContextSize & (ContextSize - 1)) == 0, "ContextSize must be a power of 2.")` — guarantees branchless wrap-around via bitwise AND masking.
- **Fields**:
  - `alignas(64) mutable std::array<simd_vector<Dim>, ContextSize> memory_ring` — cache-line-aligned ring of historical `simd_vector<Dim>` pulses.
  - `alignas(64) mutable size_t head_index{0}` — cache-line-isolated write cursor, preventing false sharing with `memory_ring`.

### Compatibility Aliases (`slabflux::conduit`)
- `iron_ring_buffer<size_t N, size_t Size>` — alias for `signal_backbone<Size, N>` (note the reversed template parameter order: `Dim = Size`, `ContextSize = N`).

## 3. Algorithms, Concurrency & Invariants
- **Ring Buffer Indexing**: All ring accesses mask `head_index` with `(ContextSize - 1)` rather than using modulo division, relying on the power-of-2 `static_assert`.
- **Prefetching**: `prefetch_next()` issues `_mm_prefetch` with `_MM_HINT_T0` on `&memory_ring[(head_index + 1) & (ContextSize - 1)]` to bring the next slot into all cache levels (L1/L2/L3) ahead of the next write.
- **Signal Ingestion**: `process_signal(input)` writes `input` into `memory_ring[head_index & (ContextSize - 1)]`, advances `head_index` modulo `ContextSize`, and returns `std::optional<simd_vector<Dim>>(input)`. Both `memory_ring` and `head_index` are `mutable`, allowing `process_signal` to be `const`-qualified.
- **Integrity Checksumming**: `compute_integrity(const T& data)` delegates to `integrity_validator::compute_checksum(&data, sizeof(T))` and truncates/casts the result to `uint32_t`.

## 4. Public API & Signatures

### `slabflux::bridge`
- `template <size_t Dim> struct alignas(64) simd_vector`
  - `static constexpr size_t size()`
- `template <size_t Dim, size_t ContextSize> class signal_backbone`
  - `template <typename T> SLAB_FORCE_INLINE uint32_t compute_integrity(const T& data) noexcept`
  - `SLAB_FORCE_INLINE void prefetch_next() const noexcept`
  - `SLAB_FORCE_INLINE std::optional<simd_vector<Dim>> process_signal(const simd_vector<Dim>& input) const noexcept`

### `slabflux::conduit`
- `template <typename T> inline uint32_t compute_integrity(const T& data) noexcept`
- `template <size_t N, size_t Size> using iron_ring_buffer = signal_backbone<Size, N>`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp)
