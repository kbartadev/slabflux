# SlabFlux Core: Buffer Flush ([`buffer_flush.hpp`](../../../include/slabflux/core/buffer_flush.hpp))

## 1. Architectural Overview
On x86/x64 processors, standard store fences (`_mm_sfence()`) order stores and flush store buffers toward the cache hierarchy, but do not guarantee immediate draining of CPU Load/Store Fill Buffers (Line-Fill Buffers / Write-Combining Buffers) or provide a total memory serialization point for non-temporal or write-combining I/O.

`slabflux::core::force_lfb_drain` is a standalone, zero-dependency x86/x64 memory-subsystem synchronization primitive in `namespace slabflux::core`. It pairs `_mm_sfence()` with a `LOCK`-prefixed dummy `addq` on a stack-local word to force immediate buffer draining and full serialization, making it suitable for hardware/DMA boundaries or immediately after non-temporal (`_mm512_stream_*`) or write-combining stores when deterministic visibility is required before signaling downstream consumers or devices.

## 2. Data Structures, Memory Layout & Alignment
This header defines no classes, structs, or enums; it exposes a single free function (`force_lfb_drain`) that operates on a stack-local `uint64_t dummy = 0` target for the `LOCK`-prefixed instruction.

## 3. Algorithms, Concurrency & Invariants
1. **Store Fence**: Executes `_mm_sfence()` to order prior stores and flush store buffers toward the cache/memory hierarchy.
2. **Full Memory Serialization**: Executes `asm volatile ("lock; addq $0, %0" : "+m" (dummy) : : "memory");` on the stack-local `uint64_t`.
   - On x86/x64, a `LOCK`-prefixed instruction acts as a total serialization point for the memory subsystem, draining pending Load/Store Fill Buffers and preventing both compiler and hardware reordering across the barrier (`"memory"` clobber).
3. **Portability**: Relies on x86/x64 inline assembly (`lock; addq`) and `<immintrin.h>` (`_mm_sfence`).

## 4. Public API & Usage

```cpp
namespace slabflux::core {
    static inline void force_lfb_drain() noexcept;
}
```

- `force_lfb_drain()`: Drains CPU Load/Store Fill Buffers and enforces a full memory serialization point. Guaranteed `noexcept`.

```cpp
#include "slabflux/core/buffer_flush.hpp"

// After non-temporal or write-combining stores:
slabflux::core::force_lfb_drain();
```

## 5. Linked Headers & Related Docs
- **Header**: [`include/slabflux/core/buffer_flush.hpp`](../../../include/slabflux/core/buffer_flush.hpp)
- **Internal Dependencies**: `<cstdint>`, `<immintrin.h>` (no internal SlabFlux header dependencies)
- **Related Docs**: [core.index.md](./core.index.md)
