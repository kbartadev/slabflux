# SlabFlux SECURITY: Judge ([`slabflux/security/judge.hpp`](../../../include/slabflux/security/judge.hpp))

## 1. Architectural Overview
Namespace: `slabflux::security`

In lock-step or redundant dual-core execution, silent data corruption (SDC) or transient hardware bit-flips can cause two cores to diverge without triggering an OS trap, while naive comparison and error-handling paths introduce branch mispredictions, atomic contention on the fast path, or logging overhead that degrades deterministic latency.

`judge.hpp` provides software-level lock-step verification across two independent execution cores via `judge::verify`, a force-inlined, `[[unlikely]]`-annotated comparator for two `core::integrity_seal` outputs (`s1`, `s2`). When the seals match, it performs zero atomic writes or synchronization; when they diverge—indicating SDC, hardware faults, or cosmic-ray bit-flips—it sets `running.store(false, std::memory_order_release)` to trigger a clean teardown across downstream pipeline stages.

## 2. Data Structures & Memory Layout
`class judge` is a stateless utility class containing only a single `static` member function (`verify`). It allocates no member fields and imposes no state layout.

## 3. Algorithms & Invariants
- **Lock-Step Seal Comparison (`verify`)**:
  1. Evaluates `s1.get_seal() != s2.get_seal()`, annotated with both `__builtin_expect(..., 0)` and `[[unlikely]]` so the compiler keeps the fast path straight-line and branch-predicted as matching.
  2. On mismatch, executes `running.store(false, std::memory_order_release)` to signal downstream pipeline stages to halt cleanly.
  3. On match, returns immediately with no atomic writes or synchronization overhead.

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

class judge {
public:
    static SLAB_FORCE_INLINE void verify(const core::integrity_seal& s1,
                                         const core::integrity_seal& s2,
                                         std::atomic<bool>& running) noexcept;
};

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — Provides `SLAB_FORCE_INLINE`.
- [`slabflux/integrity_seal.hpp`](../../../include/slabflux/integrity_seal.hpp) — Provides `core::integrity_seal` and `get_seal()`.
