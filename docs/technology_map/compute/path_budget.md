# SlabFlux Compute: Path Budget ([`path_guard.hpp`](../../../include/slabflux/compute/path_guard.hpp))

> **Header status:** `path_budget` is defined in [`include/slabflux/compute/path_guard.hpp`](../../../include/slabflux/compute/path_guard.hpp) under `namespace slabflux::compute` (there is no `path_budget.hpp`).

## 1. Architectural Overview
Standard C++ loops over small, fixed-size batches emit conditional loop-back branches and may be auto-vectorized or interleaved by the compiler in ways that introduce branch-predictor jitter, unpredictable instruction-cache footprints, and variable cycle counts on latency-critical paths. Defined in `slabflux/compute/path_guard.hpp`, `path_guard.hpp` enforces static path linearity and compile-time complexity bounds on hot-path compute routines: `path_budget<MaxCycles>` serves as a compile-time cycle-budget annotation anchor for static analysis tools (`clang-tidy` or custom LLVM passes), paired with Clang loop-flattening pragmas (`SLAB_FLAT_PATH`), branch-prediction hints (`SL_EXPECT_TRUE`, `SL_EXPECT_FALSE`), and the bounded batch dispatcher `process_signal_batch` (used in `simd_engine`) to enforce straight-line, fully unrolled execution for batches of up to 16 signals.

## 2. Data Structures, Memory Layout & Alignment

### `template<size_t MaxCycles> struct path_budget`
Empty compile-time marker struct parameterized by `MaxCycles`:
- Serves as an annotation anchor for static analysis tools (e.g., `clang-tidy` or custom LLVM passes) to verify cycle-count bounds on guarded code blocks.

### Preprocessor Macros
- `SLAB_FLAT_PATH`: Expands to `_Pragma("clang loop unroll(full)")`, `_Pragma("clang loop vectorize(disable)")`, and `_Pragma("clang loop interleave(disable)")`.
- `SL_EXPECT_TRUE(x)` / `SL_EXPECT_FALSE(x)`: Wrap `__builtin_expect(!!(x), 1)` and `__builtin_expect(!!(x), 0)` to prime branch prediction.

## 3. Algorithms, Concurrency & Invariants
- **Bounded Full Loop Unrolling (`process_signal_batch`):**
  - Enforces `static_assert(BatchSize <= 16, "Batch size too large for full unrolling.")` at compile time.
  - Annotated with `SLAB_HOT SLAB_LEAF` and `SLAB_FLAT_PATH`, causing Clang to unroll `for (size_t i = 0; i < BatchSize; ++i)` into a straight-line instruction sequence with no loop-back conditional branches.
  - Invokes `logic_func(signals[i])` sequentially for each element in the batch (`noexcept`).

## 4. Public API & Usage

```cpp
#define SLAB_FLAT_PATH ...
#define SL_EXPECT_TRUE(x)  __builtin_expect(!!(x), 1)
#define SL_EXPECT_FALSE(x) __builtin_expect(!!(x), 0)

namespace slabflux::compute {

template<size_t MaxCycles>
struct path_budget {};

template<typename SignalT, size_t BatchSize>
SLAB_HOT SLAB_LEAF
void process_signal_batch(SignalT* signals, auto&& logic_func) noexcept;

} // namespace slabflux::compute
```

## 5. Linked Headers & Related Docs
- **Header**: [`include/slabflux/compute/path_guard.hpp`](../../../include/slabflux/compute/path_guard.hpp)
- **Internal Dependencies**: [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/compute/no_recursion_check.hpp`](../../../include/slabflux/compute/no_recursion_check.hpp), `<cstdint>`, `<type_traits>`
- **Related Docs**: [avx512_search_backend.md](./avx512_search_backend.md), [compute.index.md](./compute.index.md)
