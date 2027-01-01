# SlabFlux SYS: Time ([`slabflux/sys/time.hpp`](../../../include/slabflux/sys/time.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard OS timekeeping (`std::chrono::system_clock`, `clock_gettime`) can incur vDSO overhead or kernel-mode fallbacks, NTP slewing discontinuities, and speculative out-of-order instruction execution around unserialized `rdtsc` reads, which skews sub-microsecond timestamping across distributed nodes.
- **What It Is For & Where It Fits:** `slabflux::sys::time` is a lightweight clock wrapper that serializes the instruction stream with `_mm_lfence()` before reading `__rdtsc()` and adds a calibrated signed offset (`global_offset_`) synchronized to a White Rabbit PTP Atomic Grandmaster TAI pulse (`sync_with_hardware_pulse`). Engineers use `absolute_now()` when low-overhead, serialized hardware timestamps aligned to a global TAI reference are needed.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`time.hpp` provides `slabflux::sys::time`, a lightweight clock wrapper that aligns the CPU Time Stamp Counter (TSC) to an external White Rabbit PTP Atomic Grandmaster TAI timeline via a calibrated signed offset.

## 2. Data Structures & Memory Layout

### `class time`
- `int64_t global_offset_{0}` — Signed offset between the local CPU TSC and the Atomic Grandmaster TAI clock (8 bytes, 8-byte aligned).

## 3. Algorithms & Invariants

### Serialized Timestamp Read (`absolute_now`)
1. Executes `_mm_lfence()` to serialize instruction retirement prior to reading the TSC, preventing speculative out-of-order TSC sampling.
2. Returns `__rdtsc() + global_offset_`.

### Hardware Pulse Calibration (`sync_with_hardware_pulse`)
- Computes `global_offset_ = static_cast<int64_t>(pulse_tai - __rdtsc())` from an incoming White Rabbit hardware pulse timestamp `pulse_tai`.

**Invariants**:
- Assumes a 1:1 nominal ratio between TSC ticks and nanoseconds (no frequency multiplier is applied; only an additive offset `global_offset_` is maintained).
- `global_offset_` is non-atomic; concurrent calls to `sync_with_hardware_pulse()` and `absolute_now()` require external synchronization.

## 4. Public API

```cpp
namespace slabflux::sys {

    class time {
    public:
        inline uint64_t absolute_now() const noexcept;
        void sync_with_hardware_pulse(uint64_t pulse_tai);
    };

}
```

## 5. Internal Dependencies
None. This header depends only on `<cstdint>` and `<x86intrin.h>`.
