# SlabFlux Compute: Stack Monitor ([`no_recursion_check.hpp`](../../../include/slabflux/compute/no_recursion_check.hpp))

## 1. Architectural Overview
Unbounded or deep recursion in C++ compute pipelines causes variable stack-frame growth, stack overflows, and unpredictable instruction-cache behavior, while runtime recursion guards using thread-local counters add branch and memory overhead to every call.

Defined in `slabflux::compute` alongside the global preprocessor macros `SLAB_LEAF`, `SLAB_PURE`, and `SLAB_FLATTEN`, `stack_monitor` enforces a flat, non-recursive execution model so hot-path stack frames remain constant and predictable. Rather than incurring runtime overhead, it combines GCC/Clang function attributes with a compile-time template depth analyzer (`compile_time_depth_analyzer`) and CI/CD `.su` stack-usage auditing guidance; all checks are compile-time `static_assert`s or compiler optimization attributes. Engineers apply these attributes and `compile_time_depth_analyzer` to hot-path compute functions and template pipelines to bound stack depth and flatten call graphs.

## 2. Data Structures, Memory Layout & Alignment

### Compiler Attribute Macros
- `SLAB_LEAF` (`__attribute__((leaf, nothrow))`): Marks a function as a terminal node in the execution graph that cannot call functions in the current translation unit or re-enter SlabFlux core.
- `SLAB_PURE` (`[[gnu::pure]] [[nodiscard]]`): Indicates the return value depends only on arguments (and non-volatile memory), enabling dead-call elimination.
- `SLAB_FLATTEN` (`[[gnu::flatten]]`): Instructs the compiler to inline every call inside the annotated function into a linear instruction block.

### `class stack_monitor`
- `template<auto Func> static constexpr void verify_terminal()`: Compile-time hook documenting CI/CD call-graph auditing via compiler `.su` stack-usage files (`-fstack-usage -Wstack-usage=1024 -Werror`).
- `template <typename T, size_t Depth = 0> struct compile_time_depth_analyzer`:
  - `static_assert(Depth < 5, "Deep recursion detected. SlabFlux pipelines must be strictly flat to ensure O(1) determinism.");`
  - `static constexpr bool valid = true;`

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time Depth Enforcement:** Any recursive template instantiation chain of `compile_time_depth_analyzer<T, Depth>` reaching `Depth >= 5` fails compilation via `static_assert`.
- **Leaf Terminal Example (`calculate_midpoint`):** Annotated with `SLAB_PURE SLAB_LEAF` and `noexcept`, computing `(bid + ask) * 0.5` without stack spills or re-entrancy.
- **Concurrency:** Stateless compile-time utilities and pure functions; inherently thread-safe.

## 4. Public API & Signatures

```cpp
#define SLAB_LEAF __attribute__((leaf, nothrow))
#define SLAB_PURE [[gnu::pure]] [[nodiscard]]
#define SLAB_FLATTEN [[gnu::flatten]]

namespace slabflux::compute {

    class stack_monitor {
    public:
        template<auto Func>
        static constexpr void verify_terminal();

        template <typename T, size_t Depth = 0>
        struct compile_time_depth_analyzer {
            static_assert(Depth < 5, "Deep recursion detected. "
                                     "SlabFlux pipelines must be strictly flat to ensure O(1) determinism.");
            static constexpr bool valid = true;
        };
    };

    SLAB_PURE SLAB_LEAF
    inline double calculate_midpoint(double bid, double ask) noexcept;

} // namespace slabflux::compute
```

## 5. Internal Dependencies
None (uses `<cstddef>` only).
