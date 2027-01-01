# SlabFlux Math: Fixed-Point Mathematics ([`fixed_math.hpp`](../../../include/slabflux/math/fixed_math.hpp))

## 1. Architectural Overview
In distributed state replication, standard IEEE-754 floating-point arithmetic (`float`, `double`) is dangerous: different CPU microarchitectures (e.g., AMD Zen 4 vs. Intel Skylake), or even the same CPU using different instruction sets (x87 FPU vs. AVX2/FMA), can produce microscopic rounding discrepancies. Over millions of iterations, these errors compound, causing the causal mesh to diverge and fracture, while hardware integer division (`IDIV`) introduces high, data-dependent latency on hot loops.

The `fixed_math` module enforces 100% deterministic, cross-platform arithmetic by using fixed-point integers to represent fractional values, providing compile-time fixed-point scaling (`fixed_topology_synthesis<FractionalBits>`) and constant-time reciprocal integer division (`fast_div<Divisor>`) for SlabFlux's compute and state-replication layers. Use this module whenever numerical state transitions must be bit-reproducible across nodes or when dividing by compile-time-known constants in latency-critical pipelines.

## 2. Integer-Backed Precision
The system utilizes a base integer type (usually `int64_t`) combined with a compile-time scaling factor (e.g., `10^8` for ultra-precise financial increments).
- **Addition/Subtraction**: Handled via standard, single-cycle integer ALU operations. No rounding errors exist.
- **Multiplication/Division**: Requires bit-shifting and double-wide integer upcasting (`__int128`) to prevent overflow during intermediate calculations.

## 3. Compile-Time Scaling (Metaprogramming)
To prevent runtime division overhead when converting between different fractional bases:
- The `fixed_point<T, Scale>` template forces the compiler to pre-calculate normalization constants.
- Multiplying a `fixed_point<int64_t, 1000>` by a `fixed_point<int64_t, 100>` scales perfectly via integer arithmetic, without invoking unpredictable floating-point emulation.

## 4. Hardware Optimization
Because `fixed_math` relies purely on `int32_t` and `int64_t`, it can be mapped perfectly to AVX2/AVX-512 integer execution units (`_mm512_add_epi64`, `_mm512_mullo_epi64`). This allows the `vector_lane_engine` to calculate exact financial pricing models or portfolio risk matrices in parallel, with zero mathematical drift across the entire cluster.

## API & Symbols Reference
- `struct fixed_topology_synthesis`
- `synthesize_scale()`
- `synthesize_inverse()`
- `from_double()`
- `to_double()`
- `fast_div()`
- `constexpr()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
