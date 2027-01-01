# SlabFlux HW: Buffer Flush (`slabflux/core/buffer_flush.hpp`)

## Background & Purpose

- **Why It Exists (The Problem):** Non-temporal and write-combining (WC) stores bypass normal cache-coherent store paths and sit in CPU Write-Combining buffers or Load/Store Fill Buffers (LFBs). A standalone `_mm_sfence()` orders stores relative to each other, but does not always guarantee full microarchitectural drain of fill buffers before subsequent device-visible or cross-domain reads/writes execute. Using a global atomic variable for serialization would also introduce cross-core cache-line bouncing.
- **What It Is For & Where It Fits:** Provides `force_lfb_drain()`, a thread-local x86-64 hardware serialization barrier that combines `_mm_sfence()` with a `lock`-prefixed read-modify-write on a stack-local `uint64_t`. Downstream streaming and non-temporal writers (see [Non-Temporal Writer](./non_temporal_writer.md) and [I/O Buffer Flush](../io/buffer_flush.md)) call it after issuing streaming stores when writes must be completely drained from CPU buffers before proceeding.

## 1. Architectural Overview
- **Namespace:** `slabflux::core`
- **Role:** Provides a hardware memory-subsystem serialization barrier for draining Write-Combining (WC) buffers and Load/Store Fill Buffers (LFBs) on x86-64 processors.
- **Justification:** A standalone `_mm_sfence()` orders prior stores and flushes store-buffer entries, but does not always guarantee full serialization across all microarchitectural fill buffers before subsequent memory or device-visible operations proceed. `force_lfb_drain()` pairs `_mm_sfence()` with a `lock`-prefixed read-modify-write instruction to establish a total hardware serialization point.

## 2. Data Structures & Memory Layout
This header defines no structs, classes, or enums, and maintains no persistent or shared state. It operates solely on a transient stack-local `uint64_t dummy = 0`.

## 3. Algorithms & Invariants
`force_lfb_drain()` executes a two-stage hardware drain:
1. **Store Fence (`_mm_sfence()`):** Serializes all prior store instructions (including non-temporal / write-combining stores) so they are ordered before subsequent stores.
2. **Locked Stack Serialization:** Declares `uint64_t dummy = 0` on the caller's stack and executes:
   ```cpp
   asm volatile ("lock; addq $0, %0" : "+m" (dummy) : : "memory");
   ```
   - On x86-64, a `lock`-prefixed instruction acts as a full memory-ordering and serialization barrier, forcing the CPU to drain Load/Store Fill Buffers.
   - Targeting a thread-local stack variable (`dummy`) avoids cross-core cache-line bouncing and false sharing that would occur if a shared global address were used.
   - The `"memory"` clobber prevents the compiler from reordering memory reads or writes across the drain point.

## 4. Public API & Usage
```cpp
namespace slabflux::core {
    static inline void force_lfb_drain() noexcept;
}
```
- **`force_lfb_drain() noexcept`**: Drains store buffers and Load/Store Fill Buffers using `_mm_sfence()` followed by a locked zero-add on a stack-local `uint64_t`.

### Usage Example
```cpp
#include "slabflux/core/buffer_flush.hpp"

void publish_streaming_writes() noexcept {
    // ... non-temporal or write-combining stores ...
    slabflux::core::force_lfb_drain();
}
```

## 5. Headers & Related Docs
- **Header:** [`include/slabflux/core/buffer_flush.hpp`](../../../include/slabflux/core/buffer_flush.hpp)
- **Related Docs:**
  - [I/O Buffer Flush](../io/buffer_flush.md)
  - [Non-Temporal Writer](./non_temporal_writer.md)
  - [HW Index](./hw.index.md)
