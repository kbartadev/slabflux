# SlabFlux I/O: Hardware Shaper ([`slabflux/io/hardware_shaper.hpp`](../../../include/slabflux/io/hardware_shaper.hpp))

## 1. Architectural Overview
Submitting outbound packets as fast as a CPU core can generate them creates micro-bursts that overflow switch buffers and cause packet loss, whereas OS sleep or timer calls (`nanosleep`, `std::this_thread::sleep_for`) incur microsecond-scale syscall and scheduler jitter that breaks sub-microsecond Inter-Packet Gap (IPG) pacing. `slabflux::io::hardware_shaper` solves this by enforcing deterministic, core-local TSC-based transmission pacing on outbound TX hot paths, converting frame byte sizes into CPU cycle budgets so outbound frames are separated by precise IPG intervals without OS syscalls. It sits immediately upstream of NIC or egress submission on a core-pinned TX thread whenever outbound traffic must be rate-shaped to link speed.

- **Execution & Concurrency Model**: Designed for single-threaded, core-pinned TX hot paths (`SLAB_FORCE_INLINE`). Uses no locks, atomics, or OS sleep syscalls; relies exclusively on serialized x86 Time Stamp Counter (`__rdtsc()`) polling.

## 2. Data Structures, Memory Layout & Alignment
- **`template <std::size_t LinkSpeedGbps, std::size_t CpuFreqMhz> struct hardware_flow_spec`**:
  - Compile-time specification deriving the cycle-to-byte ratio:
    `static constexpr double cycles_per_byte = static_cast<double>(CpuFreqMhz) / (static_cast<double>(LinkSpeedGbps) * 125.0);`
    (derived from `(CpuFreqMhz * 10^6) / ((LinkSpeedGbps * 10^9) / 8)`).
- **`struct dynamic_flow_spec`**:
  - Tag type for runtime-configured shapers with `static constexpr double cycles_per_byte = 0.0`.
- **`template <typename FlowSpec = dynamic_flow_spec> class alignas(64) hardware_shaper`**:
  - Cache-line aligned (`alignas(64)`) to prevent false sharing with adjacent core-local state.
  - Private fields:
    - `uint64_t next_tx_cycle_{0}` — Target TSC timestamp for the next permitted transmission.
    - `const double cycles_per_byte_` — Immutable cycle cost per transmitted byte.
  - **CTAD Deduction Guide**: `hardware_shaper(double, double) -> hardware_shaper<dynamic_flow_spec>;`

## 3. Algorithms, Concurrency & Invariants
- **Cycle-Gated Pacing (`pace_transmission`)**:
  1. Computes the frame's cycle cost: `cost_cycles = static_cast<uint64_t>(static_cast<double>(frame_size) * cycles_per_byte_)`.
  2. Enters a serialized spin loop: executes `_mm_lfence()` to prevent speculative `RDTSC` reordering, reads `current_cycle = __rdtsc()`, breaks once `current_cycle >= next_tx_cycle_`, and executes `_mm_pause()` on each idle iteration to reduce pipeline power and SMT contention.
  3. Advances the pacing boundary to `next_tx_cycle_ = current_cycle + cost_cycles` (anchoring to the actual observed `current_cycle` rather than accumulating unbounded credit debt across idle periods).
- **Invariants**:
  - Assumes a constant, invariant-rate TSC (`invariant_tsc`) on x86/x86-64 hardware and a pinned thread so core TSC offsets do not skew across cores.

## 4. Public API & Signatures
- `template <std::size_t LinkSpeedGbps, std::size_t CpuFreqMhz> struct hardware_flow_spec`
  - `static constexpr double cycles_per_byte`
- `struct dynamic_flow_spec`
  - `static constexpr double cycles_per_byte = 0.0`
- `template <typename FlowSpec = dynamic_flow_spec> class alignas(64) hardware_shaper`
  - `explicit hardware_shaper() noexcept` — Initializes `next_tx_cycle_` to `__rdtsc()` and `cycles_per_byte_` to `FlowSpec::cycles_per_byte`.
  - `hardware_shaper(double link_speed_gbps, double cpu_freq_ghz) noexcept` — Dynamic fallback constructor computing `cycles_per_byte_` as `(cpu_freq_ghz * 1000.0) / (link_speed_gbps * 125.0)`.
  - `SLAB_FORCE_INLINE void pace_transmission(std::size_t frame_size) noexcept` — Spins until the TSC reaches `next_tx_cycle_`, then advances `next_tx_cycle_` by the cycle cost of `frame_size`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
