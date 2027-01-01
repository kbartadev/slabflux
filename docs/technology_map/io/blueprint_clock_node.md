# Blueprint: clock_node.hpp

**Header:** [`include/slabflux/sys/clock_node.hpp`](../../../include/slabflux/sys/clock_node.hpp)

## 1. Architectural Role

`clock_node` is the hardware-anchored temporal generator for the pipeline. Running on an isolated core, it reads the CPU Time Stamp Counter (`__rdtsc()`), converts cycle deltas to nanoseconds using integer-only Q32.32 fixed-point arithmetic (avoiding FPU stalls and `std::chrono` syscalls), and emits `sys::tick_event` messages into an SPSC conduit at a configured nanosecond resolution.

## 2. Core Components & API Quick-Reference

### `template<typename Allocator, typename Bus> class alignas(64) clock_node` (`slabflux::io`)
- **Constructor**: `clock_node(Allocator& pool, Bus& bus, uint64_t resolution_ns)`
  - Stores references to `mem_pool_` and `time_bus_`, sets `resolution_ns_`, and calls `calibrate_hardware_tsc()`.
- **Destructor**: `~clock_node()` — Calls `stop()`. Non-copyable.
- **Execution Loop**: `void run() noexcept`
  - Captures baseline `start_tsc = __rdtsc()` and emits an initial `T=0` tick immediately (`last_tick_ns = 0ULL - resolution_ns_`).
  - Computes `elapsed_ns = ((tsc_delta * tsc_to_ns_mult_q32_) >> 32)` using `__uint128_t`.
  - When `delta >= resolution_ns_`, allocates `sys::tick_event* ev = mem_pool_.make_raw()`, populates `ev->timestamp_ns` and `ev->delta_ns`, and calls `time_bus_.push(ev)`.
  - On backpressure (`push` returns `false`), recycles `ev` via `mem_pool_.release(ev)` without spinning to prevent stale-tick time dilation.
  - Calls `_mm_pause()` each iteration until `running_.load(std::memory_order_acquire)` becomes `false`.
- **Shutdown**: `inline void stop() noexcept` — Sets `running_.store(false, std::memory_order_release)`.
- **Calibration (private)**: `void calibrate_hardware_tsc()`
  - Queries CPUID Leaf `0x15` (`(ecx * ebx) / eax`) for crystal-derived TSC frequency.
  - Falls back to `clock_gettime(CLOCK_MONOTONIC_RAW, ...)` + `__rdtsc()` over a `::usleep(10000)` (~10 ms) window if Leaf `0x15` is unavailable (throws `std::system_error` on `clock_gettime` failure).

## 3. Integration & Constraints

- **Required Interfaces**:
  - `Allocator`: Must provide `sys::tick_event* make_raw()` and `void release(sys::tick_event*)`.
  - `Bus`: Must provide `bool push(sys::tick_event*)`.
- **Hardware Assumptions**: Requires invariant TSC (`__rdtsc()`), x86 `__get_cpuid`, `_mm_pause()`, and compiler support for `__uint128_t`.
- **Core Isolation**: `run()` is an infinite polling loop; pin it to a dedicated isolated core and call `stop()` from another thread to terminate cleanly.
- **Header**: [`include/slabflux/sys/clock_node.hpp`](../../../include/slabflux/sys/clock_node.hpp)
- **Sibling Docs**: [foundation_clock_node.md](foundation_clock_node.md), [clock_node.md](clock_node.md), [../sys/tick_event.md](../sys/tick_event.md)
