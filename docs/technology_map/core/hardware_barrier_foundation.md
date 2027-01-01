# Foundation: Hardware Barrier ([`slabflux/core/hardware_barrier.hpp`](../../../include/slabflux/core/hardware_barrier.hpp))

## 1. Theoretical & Hardware Foundation
- **Compiler vs. Hardware Memory Reordering**: In C++, `std::atomic_thread_fence(std::memory_order_seq_cst)` constrains both compiler instruction scheduling and establishes sequential consistency in the C++ memory model. On x86-64 (Total Store Order, TSO), stores are not reordered with other stores and loads are not reordered with other loads, but older stores can be buffered and reordered after younger loads unless a full serializing store-load barrier is issued.
- **Full Silicon Serialization (`_mm_mfence`)**: The x86 `MFENCE` instruction (`_mm_mfence()`) serializes all load and store operations that occur prior to the fence in program order, ensuring they become globally visible before any subsequent load or store executes. Combining `std::atomic_thread_fence(std::memory_order_seq_cst)` with `_mm_mfence()` enforces both language-level and hardware-level sequential consistency across the boundary.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/hardware_barrier.hpp`](../../../include/slabflux/core/hardware_barrier.hpp).
- **Verified Symbols & Invariants**:
  - `struct hardware_barrier` in `namespace slabflux::core`.
  - `static inline void seq_cst_fence() noexcept`: Executes `std::atomic_thread_fence(std::memory_order_seq_cst);` followed by `_mm_mfence();`.

## 3. References
1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Software Developer’s Manual, Volume 3A*. (Memory Ordering and `MFENCE` instruction specification).
2. **Boehm, H.-J., & Adve, S. V.** (2008). *Foundations of the C++ Concurrency Memory Model*. PLDI.
3. **McKenney, P. E.** (2010). *Memory Barriers: a Hardware View for Software Hackers*. Linux Technology Center, IBM.
