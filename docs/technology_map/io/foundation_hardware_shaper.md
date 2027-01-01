# Foundation: hardware_shaper.hpp

**Header:** [`include/slabflux/io/hardware_shaper.hpp`](../../../include/slabflux/io/hardware_shaper.hpp)

## 1. Theoretical & Hardware Foundation

`hardware_shaper.hpp` implements core-local, cycle-accurate transmission pacing using the x86 Time Stamp Counter (TSC) to prevent burst-induced NIC queue saturation:

- **Static Cycle-to-Byte Derivation:** `hardware_flow_spec<LinkSpeedGbps, CpuFreqMhz>` precomputes `cycles_per_byte` at compile time as `CpuFreqMhz / (LinkSpeedGbps * 125.0)` (since 1 Gbps = 125 MB/s = $125 \times 10^6$ B/s and CPU frequency is in MHz = $10^6$ cycles/s). Freezing this ratio in the type signature avoids runtime division on the hot path.
- **Serialized TSC Pacing Gate:** `pace_transmission(std::size_t frame_size)` computes the frame's cycle budget (`frame_size * cycles_per_byte_`) and polls `__rdtsc()` until `current_cycle >= next_tx_cycle_`. Each poll iteration executes `_mm_lfence()` before `__rdtsc()` to serialize the instruction stream against out-of-order speculative execution of `RDTSC`, and executes `_mm_pause()` while waiting to reduce pipeline contention and power draw on SMT cores.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/hardware_shaper.hpp`](../../../include/slabflux/io/hardware_shaper.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::io`):**
  - `template <std::size_t LinkSpeedGbps, std::size_t CpuFreqMhz> struct hardware_flow_spec`: defines `static constexpr double cycles_per_byte`.
  - `struct dynamic_flow_spec`: tag type with `static constexpr double cycles_per_byte = 0.0`.
  - `template <typename FlowSpec = dynamic_flow_spec> class alignas(64) hardware_shaper`:
    - `hardware_shaper() noexcept`: initializes `next_tx_cycle_` via `__rdtsc()` and `cycles_per_byte_` from `FlowSpec::cycles_per_byte`.
    - `hardware_shaper(double link_speed_gbps, double cpu_freq_ghz) noexcept`: dynamic constructor with CTAD deduction guide `hardware_shaper(double, double) -> hardware_shaper<dynamic_flow_spec>`.
    - `void pace_transmission(std::size_t frame_size) noexcept`: serialized `_mm_lfence()` + `__rdtsc()` + `_mm_pause()` pacing loop advancing `next_tx_cycle_ = current_cycle + cost_cycles`.

## 3. References

1. **Intel Corporation.** *Intel 64 and IA-32 Architectures Software Developer's Manual*. (`RDTSC`, `LFENCE`, and `PAUSE` serialization and spin-wait behavior).
2. **Patterson, D. A., & Hennessy, J. L.** (2017). *Computer Organization and Design*.
