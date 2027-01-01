# Foundation: clock_node.hpp

**Header:** [`include/slabflux/sys/clock_node.hpp`](../../../include/slabflux/sys/clock_node.hpp)

## 1. Theoretical & Hardware Foundation
`clock_node` provides a deterministic, hardware-pinned temporal generator that injects explicit `sys::tick_event` messages into a lock-free SPSC pipeline without `std::chrono` or syscall overhead on the hot path:

- **Hardware TSC Calibration (CPUID Leaf `0x15` & Monotonic Fallback)**: During initialization, `calibrate_hardware_tsc()` queries CPUID Leaf `0x15` (`__get_cpuid(0x15, ...)`) to derive the invariant Time Stamp Counter frequency directly from the crystal clock (`(ecx * ebx) / eax`). On hardware lacking Leaf `0x15`, it calibrates `__rdtsc()` against `clock_gettime(CLOCK_MONOTONIC_RAW, ...)` over a ~10 ms `::usleep(10000)` interval.
- **Q32.32 Fixed-Point Nanosecond Conversion**: To avoid floating-point (`double`/FPU) pipeline stalls inside the hot polling loop, TSC-to-nanosecond conversion precomputes a Q32.32 fixed-point multiplier `tsc_to_ns_mult_q32_ = (1000000000ULL << 32) / hw_freq_hz_` and evaluates `(static_cast<__uint128_t>(tsc_delta) * tsc_to_ns_mult_q32_) >> 32`.
- **Backpressure-Aware Tick Dropping**: If `time_bus_.push(ev)` fails due to downstream backpressure, `clock_node` drops the tick and immediately calls `mem_pool_.release(ev)` rather than spinning—preventing "time dilation" where stale timestamps would be delivered later.
- **Pipeline Yielding & Cache Isolation**: The `running_` sentinel is `alignas(64)` to avoid false sharing, polled with `std::memory_order_acquire` (paired with `std::memory_order_release` in `stop()`), and the loop issues `_mm_pause()` to reduce contention on hyper-threaded cores.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/sys/clock_node.hpp`](../../../include/slabflux/sys/clock_node.hpp)
- **Namespace**: `slabflux::io`
- **Verified Symbols & Invariants**:
  - `template<typename Allocator, typename Bus> class alignas(64) clock_node`:
    - `clock_node(Allocator& pool, Bus& bus, uint64_t resolution_ns)`: Stores pool/bus references and `resolution_ns_`, then calls `calibrate_hardware_tsc()`.
    - `run() noexcept`: Samples `__rdtsc()`, converts `tsc_delta` to `elapsed_ns` via 128-bit Q32.32 fixed-point arithmetic, throttles at `delta >= resolution_ns_`, allocates `sys::tick_event*` via `mem_pool_.make_raw()`, pushes to `time_bus_` (releasing back to `mem_pool_` on failure), and yields with `_mm_pause()` until `running_.load(std::memory_order_acquire)` becomes false.
    - `stop() noexcept`: Executes `running_.store(false, std::memory_order_release)`.
    - `calibrate_hardware_tsc()`: Derives `hw_freq_hz_` and `tsc_to_ns_mult_q32_` via CPUID Leaf `0x15` or `CLOCK_MONOTONIC_RAW` fallback.

## 3. References
1. **Lamport, L.** (1978). *Time, Clocks, and the Ordering of Events in a Distributed System*. Communications of the ACM.
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Software Developer's Manual* (Invariant TSC, `RDTSC`, `PAUSE`, and CPUID Leaf `0x15`).
