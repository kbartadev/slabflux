# Foundation: buffer_flush.hpp

**Header:** [`include/slabflux/core/buffer_flush.hpp`](../../../include/slabflux/core/buffer_flush.hpp)

## 1. Theoretical & Hardware Foundation
On x86-64 processors, non-temporal stores and write-combining (WC) memory writes are buffered in the CPU's Line Fill Buffers (LFB) / Write-Combining Buffers (WCB) before being drained to the memory controller or PCIe root complex:

- **Store Fencing (`_mm_sfence`)**: `_mm_sfence()` orders all prior stores and flushes write-combining buffers so that preceding writes become globally visible before subsequent stores.
- **Full Memory Subsystem Serialization (`lock; addq $0, %0`)**: Executing a `LOCK`-prefixed read-modify-write instruction (`lock; addq $0, dummy`) on a local stack variable acts as a full hardware memory barrier on x86-64, draining pending store buffers and ensuring all Load/Store Fill Buffers are retired before execution proceeds past the barrier. (Note: `buffer_flush.hpp` does not invoke `_mm_clwb`.)

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/buffer_flush.hpp`](../../../include/slabflux/core/buffer_flush.hpp)
- **Namespace**: `slabflux::core`
- **Verified Symbols & Invariants**:
  - `static inline void force_lfb_drain() noexcept`: Calls `_mm_sfence()`, allocates `uint64_t dummy = 0`, and executes `asm volatile ("lock; addq $0, %0" : "+m" (dummy) : : "memory");`.

## 3. References
1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Software Developer's Manual* (`SFENCE` and `LOCK` prefix serialization semantics).
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual* (Write-Combining Buffers and store buffer draining).
