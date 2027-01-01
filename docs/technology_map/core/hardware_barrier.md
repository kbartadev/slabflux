# SlabFlux Core: Hardware Barrier ([`hardware_barrier.hpp`](../../../include/slabflux/core/hardware_barrier.hpp))

## 1. Architectural Overview
Compilers and out-of-order CPUs reorder loads and stores across weakly ordered boundaries, and a C++ `std::atomic_thread_fence` alone may not serialize hardware-visible memory operations against memory-mapped I/O, DMA descriptors, or non-temporal stores. In `slabflux::core`, `hardware_barrier` addresses this by providing `hardware_barrier::seq_cst_fence()`, a stateless inline utility that pairs `std::atomic_thread_fence(std::memory_order_seq_cst)` with an explicit x86-64 `_mm_mfence()` instruction. Engineers use it at critical synchronization boundaries—such as persistent/eternal memory commits or hardware descriptor handoffs—where strict total load/store ordering must be enforced at both the compiler and CPU pipeline levels.

## 2. Data Structures, Memory Layout & Alignment
- **`struct hardware_barrier`**: Stateless utility struct with zero member fields (`sizeof(hardware_barrier) == 1`).

## 3. Algorithms, Concurrency & Invariants
- **`seq_cst_fence()`**:
  - Calls `std::atomic_thread_fence(std::memory_order_seq_cst)` to establish a compiler-level and C++ memory-model sequentially consistent barrier.
  - Explicitly follows with `_mm_mfence()` to serialize all prior and subsequent load and store operations in the hardware execution pipeline before proceeding.

## 4. Public API & Usage
- `static inline void seq_cst_fence() noexcept` — Executes `std::atomic_thread_fence(std::memory_order_seq_cst)` followed by `_mm_mfence()`.

```cpp
slabflux::core::hardware_barrier::seq_cst_fence();
```

## 5. Linked Headers & Related Docs
- [`include/slabflux/core/hardware_barrier.hpp`](../../../include/slabflux/core/hardware_barrier.hpp)
- Related: [Eternal Memory](eternal_memory.md)
