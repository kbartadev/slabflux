# SlabFlux Core: Prefetch Orchestrator ([`slabflux/core/prefetch_orchestrator.hpp`](../../../include/slabflux/core/prefetch_orchestrator.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

In pointer-based ring buffers, dereferencing the next dequeued `T*` payload often stalls the CPU pipeline waiting on L3 or DRAM fetches, because hardware stream prefetchers cannot predict scattered target addresses ahead of time.

`prefetch_orchestrator<T, Distance>` is a stateless helper that provides software prefetching for high-frequency, power-of-two pointer ring buffers. By inspecting `ring[(current_idx + Distance) & mask]` ahead of the consumer cursor and issuing non-blocking `_mm_prefetch(..., _MM_HINT_T0)` hints for non-null pointers, it overlaps DRAM/L3 memory fetch latency with the processing of earlier slots.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename T, size_t Distance> struct prefetch_orchestrator`**: Stateless compile-time parameterized helper.

## 3. Algorithms, Concurrency & Invariants
- `hint_next(T** ring, size_t current_idx, size_t mask)` computes `size_t target_idx = (current_idx + Distance) & mask`.
- Assumes `ring` has a power-of-two capacity with `mask = capacity - 1`.
- Reads `void* ptr = ring[target_idx]` and, if `ptr != nullptr` (`[[likely]]`), invokes `_mm_prefetch(static_cast<const char*>(ptr), _MM_HINT_T0)` to prefetch the target address into all cache levels (L1/L2/L3).
- Safe to call speculatively: null entries are skipped without issuing a prefetch instruction.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    template <typename T, size_t Distance>
    struct prefetch_orchestrator {
        static inline void hint_next(T** ring, size_t current_idx, size_t mask) noexcept;
    };
}
```
