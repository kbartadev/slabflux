# SlabFlux Core: Speculative Guard

**Header:** [`include/slabflux/core/speculative_guard.hpp`](../../../include/slabflux/core/speculative_guard.hpp)  
**Namespace:** `slabflux::core`

## 1. Architectural Overview
Modern superscalar processors rely on branch prediction and speculative execution to sustain instruction-level parallelism, which exposes Spectre v1 (bounds-check bypass) microarchitectural side-channel vulnerabilities when indexing memory with untrusted offsets. Enabling global OS or compiler speculative-execution mitigations across all code paths severely degrades deterministic hot-path latency.

`speculative_guard.hpp` provides `slabflux::core::fence_speculation()`, a targeted, zero-allocation, stateless `_mm_lfence()` hardware execution barrier. Engineers place it immediately after bounds validation at untrusted ingress boundaries—such as before indexing arenas or lookup tables with external payload offsets—to serialize execution and contain speculative execution without penalizing internal branchless paths.

## 2. Data Structures & Memory Layout
This header defines no structs, classes, or stateful data structures. It exposes a single stateless `static inline` free function wrapping the x86 SSE2 `_mm_lfence()` intrinsic from `<immintrin.h>`.

## 3. Algorithms & Invariants
- **Execution Serialization (`fence_speculation`)**: Invokes `_mm_lfence()`, which prevents the processor from speculatively executing any instruction following the fence until all prior instructions—such as bounds checks on untrusted offsets or indices—have completed locally.
- **Surgical Placement**: Intended to be placed immediately after bounds validation at ingress boundaries (for example, before indexing into lookup tables or arenas with untrusted payload offsets).
- **Concurrency & Safety**: Marked `noexcept`. Thread-safe by definition because it operates solely on the executing hardware thread's instruction pipeline.

## 4. Public API & Usage
```cpp
namespace slabflux::core {
    static inline void fence_speculation() noexcept;
}
```

### Example
```cpp
if (offset < table_size) {
    slabflux::core::fence_speculation();
    const auto entry = table[offset];
}
```

## 5. Headers & Related Docs
- Header: [`include/slabflux/core/speculative_guard.hpp`](../../../include/slabflux/core/speculative_guard.hpp)
