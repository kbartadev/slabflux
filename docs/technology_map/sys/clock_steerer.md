# SlabFlux SYS: Clock Steerer ([`slabflux/sys/clock_steerer.hpp`](../../../include/slabflux/sys/clock_steerer.hpp))

## Background & Purpose
- **Why It Exists:** Raw CPU Time Stamp Counter (TSC) frequencies drift relative to wall-clock references due to crystal tolerances and thermal variations, while compensating with `clock_gettime()` syscalls or floating-point `double` multipliers introduces kernel transitions or FPU/vector-unit state penalties on integer hot paths.
- **What It Is For & Where It Fits:** `clock_steerer` maintains a Q32.32 fixed-point integer frequency multiplier adjusted via `steer(nanoseconds_error)` and applied via `apply(tsc_delta)` using 128-bit integer arithmetic (`__uint128_t`), eliminating FPU dependencies and 64-bit overflow. It sits in the time-synchronization layer to convert raw TSC cycle deltas into steered nanoseconds for deterministic timestamping and latency measurement. Use it wherever TSC deltas must be disciplined against clock drift without syscalls or floating-point math.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`clock_steerer` implements deterministic Time Stamp Counter (TSC) drift compensation without floating-point unit (FPU) dependency. It maintains a Q32.32 fixed-point frequency multiplier to scale raw TSC cycle deltas into synchronized nanoseconds and dynamically adjusts the multiplier in response to measured temporal error.

## 2. Dependencies
- Standard library: `<cstdint>`
- Internal dependencies:
  - [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) (`SLAB_FORCE_INLINE`)

## 3. Data Structures & Memory Layout

### `slabflux::sys::clock_steerer`
```cpp
class clock_steerer {
    uint64_t multiplier_{1ULL << 32};
public:
    SLAB_FORCE_INLINE void steer(int64_t nanoseconds_error) noexcept;
    [[nodiscard]] SLAB_FORCE_INLINE uint64_t apply(uint64_t tsc_delta) const noexcept;
};
```
- **Memory Footprint:** 8 bytes (`uint64_t multiplier_`), 8-byte natural alignment.
- **Fixed-Point Format:** Q32.32 unsigned fixed-point representation (`32` integer bits, `32` fractional bits). The initial value `1ULL << 32` represents `1.0`.

## 4. Public API & Signatures

### `steer`
```cpp
SLAB_FORCE_INLINE void steer(int64_t nanoseconds_error) noexcept
```
- Adjusts `multiplier_` based on the observed `nanoseconds_error`:
  ```cpp
  multiplier_ += static_cast<int64_t>(nanoseconds_error * 429);
  ```
- Uses an adjustment coefficient of `429` ($\approx 10^{-7} \times 2^{32}$), corresponding to an approximate $10^{-7}$ fractional gain per nanosecond of error.

### `apply`
```cpp
[[nodiscard]] SLAB_FORCE_INLINE uint64_t apply(uint64_t tsc_delta) const noexcept
```
- Scales a raw `tsc_delta` into synchronized nanoseconds:
  ```cpp
  return static_cast<uint64_t>((static_cast<__uint128_t>(tsc_delta) * multiplier_) >> 32);
  ```

## 5. Algorithms & Invariants
- **Overflow-Free Scaling:** `apply()` widens `tsc_delta` to `__uint128_t` before multiplying by `multiplier_`, preventing 64-bit intermediate overflow prior to the 32-bit right shift.
- **FPU-Free Execution:** All arithmetic uses integer and 128-bit integer operations (`__uint128_t`), avoiding FPU state transitions on latency-critical hot paths.
- **Compiler Requirement:** Relies on compiler support for `__uint128_t` (64-bit GCC/Clang targets).
