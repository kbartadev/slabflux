# Blueprint: hardware_shaper.hpp

**Header:** [`include/slabflux/io/hardware_shaper.hpp`](../../../include/slabflux/io/hardware_shaper.hpp)

## 1. Architectural Role

`hardware_shaper` is a core-local, RDTSC-based transmission pacer that enforces wire-rate bandwidth bounds between frames to prevent micro-burst packet drops at the NIC or switch without OS timers or syscalls.

## 2. Core Components & API Quick-Reference

- **Namespace:** `slabflux::io`
- **Compile-Time Flow Specification:**
  - `template <std::size_t LinkSpeedGbps, std::size_t CpuFreqMhz> struct hardware_flow_spec`
    - `static constexpr double cycles_per_byte = static_cast<double>(CpuFreqMhz) / (static_cast<double>(LinkSpeedGbps) * 125.0);`
  - `struct dynamic_flow_spec` (`cycles_per_byte = 0.0`, tag for runtime configuration).
- **Class:** `template <typename FlowSpec = dynamic_flow_spec> class alignas(64) hardware_shaper`
  - **Constructors:**
    - `explicit hardware_shaper() noexcept`: initializes `next_tx_cycle_` from `__rdtsc()` and `cycles_per_byte_` from `FlowSpec::cycles_per_byte`.
    - `hardware_shaper(double link_speed_gbps, double cpu_freq_ghz) noexcept`: runtime configuration fallback (with CTAD deduction guide `hardware_shaper(double, double) -> hardware_shaper<dynamic_flow_spec>`).
  - **Method:**
    - `SLAB_FORCE_INLINE void pace_transmission(std::size_t frame_size) noexcept`: computes `cost_cycles = static_cast<uint64_t>(static_cast<double>(frame_size) * cycles_per_byte_)`, spins using `_mm_lfence()`, `__rdtsc()`, and `_mm_pause()` until `current_cycle >= next_tx_cycle_`, then sets `next_tx_cycle_ = current_cycle + cost_cycles`.

## 3. Integration & Constraints

- **TSC Invariance:** Assumes an invariant, core-synchronized TSC (`__rdtsc()`) and that `pace_transmission` is called from a single pinned thread (no atomic synchronization on `next_tx_cycle_`).
- **Serialization:** Uses `_mm_lfence()` before `__rdtsc()` to prevent out-of-order speculative reads of the timestamp counter.
- **Related Files:**
  - Header: [`include/slabflux/io/hardware_shaper.hpp`](../../../include/slabflux/io/hardware_shaper.hpp)
  - Foundation: [`foundation_hardware_shaper.md`](foundation_hardware_shaper.md)
