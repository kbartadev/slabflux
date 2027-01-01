# SlabFlux HW: Cache Demotion & Cache-Line Isolation

> **Header status:** No `include/slabflux/hw/cache_demotion.hpp` header is currently present in `include/`. Structural cache-line isolation is implemented in [`include/slabflux/core/cache_shield.hpp`](../../../include/slabflux/core/cache_shield.hpp), L3 cache partitioning in [`include/slabflux/sys/cache_partitioner.hpp`](../../../include/slabflux/sys/cache_partitioner.hpp), and active `_mm_cldemote` usage in [`include/slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp).

## 1. Architectural Overview
Without explicit cache-hierarchy management, bursts of cold I/O or retransmission frames can evict hot domain state from L1/L2 caches, neighboring threads can invalidate each other's cache lines via false sharing, and noisy processes can compete for shared L3 cache ways—causing unpredictable latency spikes on critical paths.

To prevent cache pollution and coherency interference across core, system, and network subsystems, SlabFlux uses three complementary mechanisms present in the codebase:
1. **Compile-Time Cache-Line Isolation (`slabflux::core::cache_shield`):** Pads and aligns wrapped types to exact multiples of `CacheLineSize` (default `64` bytes) to prevent false sharing and interconnect coherency interference.
2. **Hardware L3 Set Partitioning (`slabflux::sys::cache_partitioner`):** Uses Linux `resctrl` (Intel Cache Allocation Technology) to bind a process to an isolated Capacity Bitmask (CBM) of L3 cache ways.
3. **Explicit Cache-Line Demotion (`_mm_cldemote`):** Applied in [`nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp) (when `__CLDEMOTE__` is defined, with `_mm_prefetch(..., _MM_HINT_T1)` fallback) to push retransmission metadata and frames out of L1/L2 after dispatch.

Engineers can use this document to select the appropriate cache-isolation mechanism for hot state, process-level L3 allocation, or cold network buffers.

## 2. Data Structures & Memory Layout

### `slabflux::core::cache_shield` ([`cache_shield.hpp`](../../../include/slabflux/core/cache_shield.hpp))
```cpp
template <typename T, size_t Align = 64>
concept ArchitectureAligned = (sizeof(T) % Align == 0) && (alignof(T) >= Align);

template<typename T, size_t CacheLineSize = 64>
struct alignas(CacheLineSize) cache_shield {
    T data;
private:
    static constexpr size_t shielded_size =
        ((sizeof(T) + CacheLineSize - 1) / CacheLineSize) * CacheLineSize;
    std::byte tail_padding_[shielded_size - sizeof(T)];
};
```
- Enforces `ArchitectureAligned<cache_shield<size_t>>` at compile time via `static_assert`.
- Guarantees `sizeof(cache_shield<T, CacheLineSize>)` is an exact integer multiple of `CacheLineSize`.

### `slabflux::sys::cache_partitioner` ([`cache_partitioner.hpp`](../../../include/slabflux/sys/cache_partitioner.hpp))
- Uses a private RAII `scoped_fd` wrapper and stack-allocated `char path[256]` and `char payload[64]` buffers for zero-allocation `resctrl` configuration.

## 3. Algorithms & Invariants
- **False-Sharing Elimination (`cache_shield`):** Rounding `sizeof(T)` up to the next `CacheLineSize` boundary ensures independent producer/consumer fields or per-thread structs never share a coherency granule.
- **Zero-Allocation L3 Partitioning (`cache_partitioner::enforce_exclusive_l3`):**
  1. Verifies `/sys/fs/resctrl` exists via `is_supported()`.
  2. Clamps `intensity` to `[2, 20]` ways (`std::max(2u, std::min(intensity, 20u))`) and builds `mask = (1 << ways) - 1`.
  3. Writes `L3:0=<hex_mask>\n` to `/sys/fs/resctrl/<group_name>/schemata` and `getpid()` to `/sys/fs/resctrl/<group_name>/tasks` using `open`/`write`/`close` on stack buffers.
- **Cache Demotion in NACK Retransmission (`nack_handler.hpp`):**
  - After squelch checks or zero-copy retransmission submission, calls `_mm_cldemote(&last_sent)` and `_mm_cldemote(frame)` when `__CLDEMOTE__` is defined (or `_mm_prefetch(..., _MM_HINT_T1)` otherwise) to avoid keeping cold retransmission state in L1.

## 4. Public API & Usage
From [`include/slabflux/core/cache_shield.hpp`](../../../include/slabflux/core/cache_shield.hpp):
- `template <typename T, size_t Align = 64> concept ArchitectureAligned`
- `template<typename T, size_t CacheLineSize = 64> struct alignas(CacheLineSize) cache_shield` (public member `T data`)

From [`include/slabflux/sys/cache_partitioner.hpp`](../../../include/slabflux/sys/cache_partitioner.hpp):
- `static bool is_supported() noexcept`
- `static void enforce_exclusive_l3(const std::string& group_name, uint32_t intensity)`

### Usage Example
```cpp
#include "slabflux/core/cache_shield.hpp"
#include "slabflux/sys/cache_partitioner.hpp"

slabflux::core::cache_shield<uint64_t> isolated_counter{};

void configure_cache() {
    if (slabflux::sys::cache_partitioner::is_supported()) {
        slabflux::sys::cache_partitioner::enforce_exclusive_l3("slabflux_hot", 4);
    }
}
```

## 5. Headers & Related Docs
- **Related Headers:**
  - [`include/slabflux/core/cache_shield.hpp`](../../../include/slabflux/core/cache_shield.hpp)
  - [`include/slabflux/sys/cache_partitioner.hpp`](../../../include/slabflux/sys/cache_partitioner.hpp)
  - [`include/slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp)
- **Related Docs:**
  - [Cache Shield Docs](./cache_shield.md)
  - [NACK Handler Docs](../net/nack_handler.md)
  - [HW Index](./hw.index.md)
