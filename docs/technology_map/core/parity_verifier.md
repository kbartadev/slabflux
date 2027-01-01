# SlabFlux Core: Parity Verifier ([`slabflux/core/parity_verifier.hpp`](../../../include/slabflux/core/parity_verifier.hpp))

## 1. Architectural Overview
Namespace: `slabflux::test`

In deterministic event-sourced and SIMD-accelerated engines, subtle non-determinism—such as uninitialized padding bytes, floating-point drift, or out-of-order state mutations—can cause a replayed state to diverge silently from live execution, making post-mortem debugging and fault reproduction unreliable.

`causal_parity_checker` and `parity_report` in `slabflux::test` provide deterministic replay parity verification for SlabFlux state snapshots by comparing a live execution `State` against a replayed `State` to detect bit-level or numerical drift. The checker dispatches at compile time across `states` arrays, AVX2 Minkowski data lattices (`read_vector`), or raw POD `memcmp` fallbacks, returning a structured `parity_report` that pinpoints the exact index (`drift_detected_at`) where state divergence first occurs for use in replay validation tests and deterministic audit harnesses.

## 2. Data Structures, Memory Layout & Alignment
- **`struct parity_report`**
  - `uint64_t events_processed`: Event count (initialized to `0` by `verify()`; intended to be populated by the caller).
  - `bool bit_identical`: `true` if no divergence was detected, `false` otherwise.
  - `uint64_t drift_detected_at`: Element or lattice index at which the first divergence occurred (`0` if none or when using raw `memcmp`).
- **`template<typename State> class causal_parity_checker`**: Stateless verification utility.

## 3. Algorithms, Concurrency & Invariants
`causal_parity_checker<State>::verify(const State& live, const State& replayed)` initializes `bool identical = (std::memcmp(&live, &replayed, sizeof(State)) == 0)` and dispatches at compile time via `if constexpr`:
1. **`states` Member Path (`requires { live.states; }`)**:
   - Computes element count from `sizeof(live.states) / sizeof(live.states[0])` for C arrays or `live.states.size()` otherwise.
   - Iterates `i` from `0` to `sz - 1`; if `std::fabs(live.states[i] - replayed.states[i]) > 1e-6`, sets `identical = false`, `drift_at = i`, and breaks.
2. **Minkowski Data Lattice Path (`requires { live.lattice_capacity; live.read_vector(0); }`)**:
   - Iterates `i` in steps of `8` up to `State::lattice_capacity`.
   - Reads `__m256` vectors via `live.read_vector(i)` and `replayed.read_vector(i)` and compares them using `_mm256_cmp_ps(v_live, v_replay, _CMP_NEQ_OQ)`.
   - If `_mm256_movemask_ps(...) != 0`, sets `identical = false`, `drift_at = i`, and breaks.
3. **POD Fallback**:
   - Evaluates `identical = (std::memcmp(&live, &replayed, sizeof(State)) == 0)`.

Note: Because `identical` is pre-initialized via `std::memcmp(&live, &replayed, sizeof(State)) == 0`, any padding-byte difference in `State` will leave `identical == false` even if the `states` or `read_vector` comparisons find no drift.

## 4. Public API & Signatures
```cpp
namespace slabflux::test {
    struct parity_report {
        uint64_t events_processed;
        bool bit_identical;
        uint64_t drift_detected_at;
    };

    template<typename State>
    class causal_parity_checker {
    public:
        static parity_report verify(const State& live, const State& replayed);
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
