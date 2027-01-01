# SlabFlux I/O: Clock Node ([`clock_node.hpp`](../../../include/slabflux/sys/clock_node.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Querying `std::chrono::system_clock::now()` or `clock_gettime()` directly inside compute logic introduces OS syscall overhead, NTP clock slewing, and non-deterministic timestamps that break deterministic event replay.
- **What It Is For & Where It Fits:** `clock_node` (`slabflux::io`) is a core-pinned producer that calibrates the hardware TSC (via CPUID Leaf `0x15` or a `CLOCK_MONOTONIC_RAW` fallback), converts `__rdtsc()` deltas to nanoseconds using FPU-free Q32.32 fixed-point arithmetic, and pushes `sys::tick_event` instances allocated from an SPSC pinned pool (`Allocator`) onto an SPSC `Bus` at a configured `resolution_ns`. Downstream compute nodes consume time as deterministic bus events alongside network traffic.

## 1. Architectural Overview
In deterministic engines, querying `std::chrono::system_clock::now()` inside business logic destroys replayability because the OS clock is non-deterministic and subject to NTP slewing. `slabflux::io::clock_node` serves as the hardware-anchored temporal generator of the SlabFlux architecture.

- **Execution & Concurrency Model:** Runs `run()` on an isolated, core-pinned producer thread. It continuously polls `__rdtsc()` and pushes `sys::tick_event` instances into a single-producer single-consumer (SPSC) bus (`Bus`) allocated from an SPSC pinned memory pool (`Allocator`). A separate thread may signal shutdown via `stop()`.
- **Replayable Temporality:** Because downstream compute nodes receive time exclusively as `sys::tick_event` messages on the bus—identically to network events—time becomes a deterministic, replayable sequence of state mutations.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename Allocator, typename Bus> class alignas(64) clock_node`
Class-level 64-byte alignment (`alignas(64)`) isolates the node from adjacent objects.

Private fields:
- `Allocator& mem_pool_` — Reference to the SPSC pinned allocator for `sys::tick_event` creation and release.
- `Bus& time_bus_` — Reference to the SPSC conduit routing `tick_event*` to the compute node.
- `const uint64_t resolution_ns_` — Minimum nanosecond interval between emitted ticks to prevent bus flooding.
- `uint64_t hw_freq_hz_{0}` — Calibrated TSC frequency in Hertz.
- `uint64_t tsc_to_ns_mult_q32_{0}` — Q32.32 fixed-point multiplier `(1000000000ULL << 32) / hw_freq_hz_` for FPU-free TSC-to-nanosecond conversion.
- `alignas(64) std::atomic<bool> running_{true}` — Cache-line-isolated run flag checked by the spin loop and cleared by `stop()`.

Non-copyable (`clock_node(const clock_node&) = delete`, `operator=` deleted).

## 3. Algorithms, Concurrency & Invariants
- **Hardware TSC Calibration (`calibrate_hardware_tsc`):**
  1. **Primary (CPUID Leaf `0x15`):** Calls `__get_cpuid(0x15, &eax, &ebx, &ecx, &edx)`. If `eax != 0 && ebx != 0 && ecx != 0`, computes `hw_freq_hz_ = (static_cast<uint64_t>(ecx) * ebx) / eax` directly from the silicon's architectural crystal clock and derives `tsc_to_ns_mult_q32_`.
  2. **Fallback (`CLOCK_MONOTONIC_RAW`):** On older silicon lacking Leaf `0x15`, samples `clock_gettime(CLOCK_MONOTONIC_RAW, ...)` and `__rdtsc()` across a `::usleep(10000)` (~10 ms) window to measure `hw_freq_hz_ = (tsc_delta * 1000000000ULL) / elapsed_ns`. Throws `std::system_error(errno, std::generic_category(), "Clock init failed")` if `clock_gettime` fails.
- **Hot-Path Spin Loop (`run`):**
  - Captures `start_tsc = __rdtsc()` and initializes `last_tick_ns = 0ULL - resolution_ns_` so the first iteration immediately satisfies `delta >= resolution_ns_` and emits a `T = 0` baseline tick.
  - Converts `tsc_delta = current_tsc - start_tsc` to nanoseconds using 128-bit integer fixed-point arithmetic without touching the FPU:
    `elapsed_ns = static_cast<uint64_t>((static_cast<__uint128_t>(tsc_delta) * tsc_to_ns_mult_q32_) >> 32)`.
  - When `delta >= resolution_ns_` (`[[unlikely]]`), allocates `sys::tick_event* ev = mem_pool_.make_raw()`, sets `ev->timestamp_ns = elapsed_ns` and `ev->delta_ns = delta`, and attempts non-blocking `time_bus_.push(ev)`.
  - **Backpressure / Anti-Time-Dilation:** If `time_bus_.push(ev)` returns `false`, it does not spin; it immediately recycles `ev` via `mem_pool_.release(ev)` and leaves `last_tick_ns` unchanged so the next successful tick reflects current physical TSC time.
  - Executes `_mm_pause()` each iteration to reduce pipeline/memory-bus contention, and checks `running_.load(std::memory_order_acquire)`.
- **Shutdown (`stop`):** Stores `false` into `running_` with `std::memory_order_release` (also called from `~clock_node()`).

## 4. Public API & Signatures
In `namespace slabflux::io`:
```cpp
template<typename Allocator, typename Bus>
class alignas(64) clock_node {
public:
    clock_node(Allocator& pool, Bus& bus, uint64_t resolution_ns);
    ~clock_node();
    clock_node(const clock_node&) = delete;
    clock_node& operator=(const clock_node&) = delete;

    void run() noexcept;
    inline void stop() noexcept;
};
```
- **`clock_node(Allocator& pool, Bus& bus, uint64_t resolution_ns)`**: Stores references/throttle and runs `calibrate_hardware_tsc()`. May throw `std::system_error` on fallback `clock_gettime` failure.
- **`~clock_node()`**: Calls `stop()`.
- **`run() noexcept`**: Enters the TSC polling loop until `stop()` is called.
- **`stop() noexcept`**: Signals `run()` to terminate via release-store on `running_`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/sys/tick_event.hpp`](../../../include/slabflux/sys/tick_event.hpp)
