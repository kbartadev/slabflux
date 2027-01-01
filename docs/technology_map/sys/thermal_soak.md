# SlabFlux SYS: Thermal Soak ([`slabflux/sys/thermal_soak.hpp`](../../../include/slabflux/sys/thermal_soak.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** A cold CPU starting from idle C-states or lower P-states exhibits transient frequency ramping, voltage-regulator settling, and cold-cache/AVX-unit power-gating delays during initial bursts of work. Standard `std::this_thread::sleep_for` or `std::chrono` loops keep the core idle rather than bringing execution units to steady-state thermal and frequency equilibrium.
- **What It Is For & Where It Fits:** `thermal_soak` provides a deterministic busy-wait pre-conditioning utility (`thermal_soak::heat_up(target_cycles)`) that executes sustained FMA/vector arithmetic (`__AVX512F__`, `__AVX2__`, or scalar fallback) for an exact `__rdtsc()` cycle count. Engineers use it during system warm-up or benchmarking harness initialization to stabilize CPU turbo/frequency behavior and thermal state before latency-critical message processing begins.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`thermal_soak.hpp` implements a CPU thermal pre-conditioning utility (`thermal_soak`) that drives execution units for a specified number of TSC cycles without invoking `std::chrono` or OS sleep primitives.

## 2. Data Structures & Memory Layout
`thermal_soak` is a stateless utility class with no member fields.

## 3. Algorithms & Invariants

### Thermal Equilibrium Loop (`heat_up`)
1. Captures the starting cycle count via `const uint64_t start = __rdtsc();`.
2. Initializes a 512-bit vector register `__m512 v_heat = _mm512_set1_ps(1.000001f);` (note: `__m512` is declared unconditionally, requiring AVX-512F vector types at compile time).
3. Spins while `__rdtsc() - start < target_cycles`, selecting the arithmetic workload at compile time:
   - `__AVX512F__`: executes `v_heat = _mm512_fmadd_ps(v_heat, v_heat, v_heat)` to sustain high FMA unit utilization and thermal output.
   - `__AVX2__`: executes `_mm256_add_epi64(_mm256_set1_epi64x(1), _mm256_set1_epi64x(1))`.
   - Fallback: executes `volatile uint64_t x = 1; x += 1;`.

**Invariants**:
- Duration is measured directly in raw `__rdtsc()` cycles rather than wall-clock time.
- Unsigned subtraction `__rdtsc() - start` handles counter wraparound cleanly for intervals shorter than $2^{64}$ cycles.

## 4. Public API

```cpp
namespace slabflux::sys {

    class thermal_soak {
    public:
        static void heat_up(uint64_t target_cycles);
    };

}
```

## 5. Internal Dependencies
None. This header depends only on `<cstdint>`, `<immintrin.h>`, and `<x86intrin.h>`.
