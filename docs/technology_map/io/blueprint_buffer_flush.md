# Blueprint: buffer_flush.hpp

**Header:** [`include/slabflux/core/buffer_flush.hpp`](../../../include/slabflux/core/buffer_flush.hpp)

## 1. Architectural Role

`buffer_flush.hpp` provides a hardware memory-serialization primitive for draining x86 Load/Store Fill Buffers (LFB) and Write-Combining Buffers (WCB). It is used when a deterministic producer must ensure buffered stores are globally visible before proceeding.

> Note: `_mm_clwb` is not used in this header; serialization is performed via `_mm_sfence()` and a locked stack memory instruction.

## 2. Core Components & API Quick-Reference

### `slabflux::core`
- `static inline void force_lfb_drain() noexcept`:
  - Issues `_mm_sfence()` to order prior stores/non-temporal writes.
  - Executes `asm volatile ("lock; addq $0, %0" : "+m" (dummy) : : "memory");` on a local stack `uint64_t dummy = 0` to act as a full memory-subsystem serialization barrier.

## 3. Integration & Constraints

- **Target Architecture**: Requires x86-64 (`<immintrin.h>` and `lock; addq` inline assembly); not portable to non-x86 ISAs without an architecture guard.
- **Hot-Path Cost**: A `LOCK`-prefixed instruction stalls store-buffer draining and serializes execution; invoke only at explicit PCIe/MMIO or cross-domain synchronization boundaries.
- **Header**: [`include/slabflux/core/buffer_flush.hpp`](../../../include/slabflux/core/buffer_flush.hpp)
- **Sibling Docs**: [foundation_buffer_flush.md](foundation_buffer_flush.md), [buffer_flush.md](buffer_flush.md)
