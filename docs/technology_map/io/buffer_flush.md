# SlabFlux I/O: Buffer Flush (`slabflux/core/buffer_flush.hpp`)

## Background & Purpose
- **Why It Exists (The Problem):** Non-temporal stores and writes to write-combining (WC) memory regions bypass normal cache coherency and can remain buffered in CPU Load/Store Fill Buffers (LFBs) or write-combining buffers even after a compiler barrier or store instruction. Ringing a NIC doorbell or advancing a shared-memory tail index before those buffers drain causes a peer core or device DMA engine to observe stale or partial data.
- **What It Is For & Where It Fits:** `force_lfb_drain()` (`slabflux::core`) executes `_mm_sfence()` followed by a thread-local `lock; addq $0` on a stack-allocated `uint64_t` to drain LFBs and serialize memory visibility without cross-core cache-line contention. Call it at I/O and IPC publication boundaries—after non-temporal or WC writes and before signaling NIC doorbells, descriptor tails, or cross-core notifications.

## 1. Architectural Overview
- **Namespace:** `slabflux::core`
- **Role in I/O:** Provides a low-level x86-64 memory-ordering and serialization barrier (`force_lfb_drain()`) for I/O and IPC boundaries. When publishing data via write-combining (WC) memory, non-temporal stores, or shared-memory/NIC rings, draining Load/Store Fill Buffers (LFBs) ensures buffered writes reach global coherency visibility before subsequent doorbells, descriptors, or cross-core notifications are issued.
- **Execution Model:** Header-only `static inline` function with zero heap allocations, no OS syscalls, and no shared state.

## 2. Data Structures & Memory Layout
No classes, structs, or persistent state are defined. The barrier operates on a transient stack-allocated `uint64_t dummy = 0`.

## 3. Algorithms & Invariants
`force_lfb_drain()` performs two ordered operations:
1. **`_mm_sfence()`:** Serializes all prior store instructions (including non-temporal / write-combining stores) so they become globally visible before later stores.
2. **Locked Stack Read-Modify-Write:**
   ```cpp
   uint64_t dummy = 0;
   asm volatile ("lock; addq $0, %0" : "+m" (dummy) : : "memory");
   ```
   - The `lock; addq $0` instruction acts as a full hardware memory-subsystem serialization point, draining Load/Store Fill Buffers.
   - Using a thread-local stack word avoids cross-core cache-line contention, and the `"memory"` clobber prevents compiler reordering across the barrier.

## 4. Public API & Usage
```cpp
namespace slabflux::core {
    static inline void force_lfb_drain() noexcept;
}
```
- **`force_lfb_drain() noexcept`**: Issues `_mm_sfence()` followed by `lock; addq $0` on a stack-local `uint64_t`.

### Usage Example
```cpp
#include "slabflux/core/buffer_flush.hpp"

void flush_io_writes() noexcept {
    // ... write payload to WC / shared memory region ...
    slabflux::core::force_lfb_drain();
    // Safe to ring NIC doorbell or publish tail index
}
```

## 5. Headers & Related Docs
- **Header:** [`include/slabflux/core/buffer_flush.hpp`](../../../include/slabflux/core/buffer_flush.hpp)
- **Related Docs:**
  - [HW Buffer Flush](../hw/buffer_flush.md)
  - [Non-Temporal Writer](../hw/non_temporal_writer.md)
  - [I/O Architecture](./io.md)
