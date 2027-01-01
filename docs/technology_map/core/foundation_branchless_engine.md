# Foundation: branchless_engine.hpp

## 1. Theoretical & Hardware Foundation
Predictable pipeline latency requires minimizing branch mispredictions, avoiding modulo division on hot paths, and isolating concurrent state across cache lines:

- **Modulo-Free Index Rotation**: Replacing integer division (`%`) with conditional subtraction (`if (col >= COLS) col -= COLS`) eliminates `DIV` instruction latency during ring or matrix traversal.
- **Branch-Prediction Hints & Lock-Free Gating**: Annotating fast-path conditions (`SL_EXPECT_TRUE`, `SL_EXPECT_FALSE`, `SL_UNLIKELY`) guides compiler basic-block layout so the hot path remains linear in the instruction cache.
- **Compile-Time Cache-Line Isolation**: Enforcing 64-byte alignment and minimum 64-byte separation between independent hot members prevents false sharing and cache-line bouncing.

## 2. Grounding in Codebase
- **Headers**:
  - [`include/slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
  - [`include/slabflux/core/asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp)
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/bound_sink.hpp`](../../../include/slabflux/core/bound_sink.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::asymmetric_dispersion_queue<T, CapacityRows>`: uses branchless rotation (`if (col >= COLS) col -= COLS`) in `push()` and `pop()`, and a zero-CAS `load(acquire)` / `store(nullptr, release)` consumer path.
  - `slabflux::core::backpressure_valve<BurstLimit, RefillRate>`: uses `SL_EXPECT_TRUE`, `SL_EXPECT_FALSE`, and `SL_UNLIKELY` in `refill()` and `try_ingest()`, plus `is_stalled()` for pipeline gating.
  - `slabflux::core::layout_verifier`: compile-time `consteval` checks (`enforce_cache_aligned`, `enforce_isolation`, `enforce_offset`) and `SLAB_ENFORCE_*` macros.
  - `slabflux::core::bound_sink<Pipeline, Event>`: forwards `handle()` directly to `pipe_.dispatch(ev)` without virtual dispatch.

## 3. References
1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*. (Branch prediction and `CMOV` predication penalties).
2. **Fowler, M.** (2005). *LMAX Architecture*. (Mechanical sympathy and keeping the critical path in L1 cache).
