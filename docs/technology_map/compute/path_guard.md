# SlabFlux Compute: Path Guard ([`slabflux/compute/path_guard.hpp`](../../../include/slabflux/compute/path_guard.hpp))

## 1. Architectural Overview
Hot-path signal loops in standard C++ suffer from loop-back branch mispredictions, compiler auto-vectorization or interleaving heuristics that throttle throughput on small batches, and unguided branch layout for rare error or recovery paths. `slabflux::compute::path_guard` (`slabflux/compute/path_guard.hpp`) enforces static path complexity and eliminates loop-level branch jitter by instructing the compiler to generate linear, fully unrolled instruction traces. Included by `simd_engine` and used in `replay_manager`'s warmup loop, it provides loop-flattening pragmas (`SLAB_FLAT_PATH`), branch-likelihood hints (`SL_EXPECT_TRUE`, `SL_EXPECT_FALSE`), the `path_budget<MaxCycles>` static-analysis marker, and `process_signal_batch` to ensure bounded hot-path loops compile into deterministic, straight-line instruction sequences.

- **Namespace**: `slabflux::compute`
- **Execution & Memory Model**: Uses Clang loop pragmas (`SLAB_FLAT_PATH`) and `__builtin_expect` branch hints (`SL_EXPECT_TRUE`, `SL_EXPECT_FALSE`) alongside `SLAB_HOT` and `SLAB_LEAF` function attributes to keep bounded hot-path batches laid out sequentially in the instruction cache without loop back-edge jumps or vector-throttling.

## 2. Data Structures, Memory Layout & Alignment
- **Preprocessor Macros**:
  - `SLAB_FLAT_PATH` — Expands to `_Pragma("clang loop unroll(full)")`, `_Pragma("clang loop vectorize(disable)")`, `_Pragma("clang loop interleave(disable)")`.
  - `SL_EXPECT_TRUE(x)` — `__builtin_expect(!!(x), 1)`.
  - `SL_EXPECT_FALSE(x)` — `__builtin_expect(!!(x), 0)`.
- `template<size_t MaxCycles> struct path_budget {}` — Static path enforcer placeholder type for static analysis tools (such as `clang-tidy` or custom LLVM passes) to verify deterministic cycle-count bounds.

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time Batch Bound**: `process_signal_batch<SignalT, BatchSize>` enforces `static_assert(BatchSize <= 16, "Batch size too large for full unrolling.")`.
- **Linearized Execution**: Applies `SLAB_FLAT_PATH` to the `for (size_t i = 0; i < BatchSize; ++i)` loop, invoking `logic_func(signals[i])` for each element so all `BatchSize` iterations are physically laid out in the I-cache without a conditional loop-back jump.

## 4. Public API & Signatures
- `template<size_t MaxCycles> struct path_budget {}`
- `template<typename SignalT, size_t BatchSize> SLAB_HOT SLAB_LEAF void process_signal_batch(SignalT* signals, auto&& logic_func) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/compute/no_recursion_check.hpp`](../../../include/slabflux/compute/no_recursion_check.hpp)
