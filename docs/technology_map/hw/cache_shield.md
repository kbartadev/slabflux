# Foundation: cache_shield.hpp

**Header:** [`include/slabflux/core/cache_shield.hpp`](../../../include/slabflux/core/cache_shield.hpp)

## Bibliography
1. Sutter, Herb. "Hardware Destructive/Constructive Interference Size", C++ Working Paper P0154R1, 2016.

## 1. Architectural Overview
Namespace: `slabflux::core`

When independent variables or per-thread structs are placed adjacently in memory without cache-line padding, writes by one core invalidate the entire 64-byte cache line for other cores reading neighboring fields (false sharing). Manual padding byte arrays are error-prone and difficult to maintain as structs evolve.

`cache_shield.hpp` addresses this by providing `cache_shield<T, CacheLineSize>` and the `ArchitectureAligned` concept in `slabflux::core` to automatically align and pad arbitrary types to exact multiples of the hardware cache line size (default 64 bytes). Wrapping per-thread counters, producer/consumer indices, or shared state fields in `cache_shield` prevents adjacent objects from sharing a hardware cache line, eliminating false sharing and interconnect coherency interference without manual padding arithmetic.

## 2. Data Structures, Memory Layout & Alignment

### `ArchitectureAligned` Concept
```cpp
template <typename T, size_t Align = 64>
concept ArchitectureAligned = (sizeof(T) % Align == 0) && (alignof(T) >= Align);
```
Requires both that `sizeof(T)` is an exact multiple of `Align` (default `64` bytes) and that `alignof(T)` is at least `Align`.

### `template<typename T, size_t CacheLineSize = 64> struct alignas(CacheLineSize) cache_shield`
- `T data;` — the wrapped payload, placed at offset `0` with `alignas(CacheLineSize)`.
- Private compile-time size calculation:
  - `static constexpr size_t shielded_size = ((sizeof(T) + CacheLineSize - 1) / CacheLineSize) * CacheLineSize;`
- Private tail padding:
  - `std::byte tail_padding_[shielded_size - sizeof(T)];`

### Compile-Time Verification
- `static_assert(ArchitectureAligned<cache_shield<size_t>>);` validates that `cache_shield<size_t>` satisfies the 64-byte alignment and size-multiple contract.

## 3. Algorithms, Concurrency & Invariants
- **False-Sharing Prevention**: Isolating per-thread or producer/consumer fields inside `cache_shield` ensures each instance occupies an exact integer number of `CacheLineSize`-byte lines, preventing unrelated writes on neighboring variables from invalidating the line.
- **Exact-Multiple Edge Case**: When `sizeof(T)` is already an exact multiple of `CacheLineSize`, `shielded_size - sizeof(T)` evaluates to `0`, which relies on compiler support for zero-length arrays (e.g., GCC/Clang).

## 4. Public API & Signatures
- `template <typename T, size_t Align = 64> concept ArchitectureAligned`
- `template<typename T, size_t CacheLineSize = 64> struct alignas(CacheLineSize) cache_shield`
  - Public member: `T data;`
