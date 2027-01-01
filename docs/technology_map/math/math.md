# SlabFlux Math: Deterministic Arithmetic & Vector Policies (`slabflux/math/`)

## 1. Architectural Overview
Standard floating-point conversions, runtime divisions (`IDIV`), and scalar math loops introduce cross-CPU rounding drift, variable instruction latency, and underutilized SIMD execution units in high-throughput compute pipelines.

Spanning `slabflux::math` and `slabflux::compute::policies`, this umbrella reference pairs [`fixed_math.hpp`](../../../include/slabflux/math/fixed_math.hpp) (`fixed_topology_synthesis`, `fast_div`) with [`mathematical_policies.hpp`](../../../include/slabflux/compute/mathematical_policies.hpp) (`ai_exponential_decay`, `physics_viscosity_integration`) to deliver deterministic, constant-time fixed-point scaling, reciprocal integer division, and SIMD FMA compute policies. By eliminating runtime floating-point drift and variable-latency hardware division, the math layer ensures bit-reproducible state transitions across heterogeneous x86-64 microarchitectures when downstream compute engines plug these stateless policies into AVX2/AVX-512 pipelines.

## 2. Data Structures & Memory Layout

### `fixed_topology_synthesis<FractionalBits>` ([`fixed_math.hpp`](../../../include/slabflux/math/fixed_math.hpp))
A stateless compile-time scaling utility parameterized by `std::size_t FractionalBits`:
- Compile-time invariant: `static_assert(FractionalBits < 64, "Fractional width exceeds register capacity.");`
- Static constants:
  - `static constexpr uint64_t SCALE = synthesize_scale();` (`1ULL << FractionalBits`)
  - `static constexpr double INV_SCALE = synthesize_inverse();` (`1.0 / static_cast<double>(1ULL << FractionalBits)`)

### Vectorized Compute Policies ([`mathematical_policies.hpp`](../../../include/slabflux/compute/mathematical_policies.hpp))
- `ai_exponential_decay` — stateless policy operating on `__m256` registers.
- `physics_viscosity_integration` — stateless policy operating on `__m512` registers.

## 3. Algorithms & Invariants
1. **Compile-Time Fixed-Point Conversion (`fixed_topology_synthesis`):**
   - `from_double(double val)` scales by `SCALE` and rounds half away from zero (`+ (val >= 0 ? 0.5 : -0.5)`), returning `int64_t`.
   - `to_double(int64_t val)` multiplies by precomputed `INV_SCALE` instead of performing a floating-point division.
2. **Constant-Time Reciprocal Division (`fast_div<Divisor>(uint32_t n)`):**
   - Enforces `static_assert(Divisor > 0, "Division by zero is undefined.");`.
   - Special-cases `Divisor == 1` (returns `n`) and powers of two (`(Divisor & (Divisor - 1)) == 0`, replaced with `n >> __builtin_ctz(Divisor)`).
   - For arbitrary divisors on targets with `__SIZEOF_INT128__`, computes `M = (0xFFFFFFFFFFFFFFFFULL / Divisor) + 1` at compile time and evaluates `(static_cast<unsigned __int128>(n) * M) >> 64`, replacing `IDIV` with a 128-bit multiply and shift.
3. **FMA Vector Policies (`mathematical_policies.hpp`):**
   - `ai_exponential_decay::compute(__m256 m_tau, const auto& ctx)` executes `_mm256_fmadd_ps(m_tau, ctx.v_scale, ctx.v_impulse)`.
   - `physics_viscosity_integration::compute(__m512 v_state, const auto& ctx)` computes `_mm512_mul_ps(_mm512_fmadd_ps(ctx.v_stim, ctx.v_conf, v_state), ctx.v_visc_scale)`.

## 4. Public API & Usage
From [`include/slabflux/math/fixed_math.hpp`](../../../include/slabflux/math/fixed_math.hpp):
- `template <std::size_t FractionalBits> struct fixed_topology_synthesis`
  - `static consteval uint64_t synthesize_scale() noexcept`
  - `static consteval double synthesize_inverse() noexcept`
  - `static SLAB_FORCE_INLINE constexpr int64_t from_double(double val) noexcept`
  - `static SLAB_FORCE_INLINE constexpr double to_double(int64_t val) noexcept`
- `template <uint32_t Divisor> SLAB_FORCE_INLINE constexpr uint32_t fast_div(uint32_t n) noexcept`

From [`include/slabflux/compute/mathematical_policies.hpp`](../../../include/slabflux/compute/mathematical_policies.hpp):
- `struct ai_exponential_decay { static SLAB_FORCE_INLINE __m256 compute(__m256 m_tau, const auto& ctx) noexcept; }`
- `struct physics_viscosity_integration { static SLAB_FORCE_INLINE __m512 compute(__m512 v_state, const auto& ctx) noexcept; }`

### Usage Example
```cpp
#include "slabflux/math/fixed_math.hpp"

using FixedQ16 = slabflux::math::fixed_topology_synthesis<16>;

constexpr int64_t fixed_price = FixedQ16::from_double(101.25);
constexpr uint32_t quotient = slabflux::math::fast_div<100>(50000);
```

## 5. Headers & Related Docs
- **Headers:**
  - [`include/slabflux/math/fixed_math.hpp`](../../../include/slabflux/math/fixed_math.hpp)
  - [`include/slabflux/compute/mathematical_policies.hpp`](../../../include/slabflux/compute/mathematical_policies.hpp)
  - [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
  - [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- **Related Docs:**
  - [Fixed Math Docs](./fixed_math.md)
  - [Transport Docs](./transport.md)
  - [Math Index](./math.index.md)
