# SlabFlux SYS: Tick Event ([`slabflux/sys/tick_event.hpp`](../../../include/slabflux/sys/tick_event.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Querying `std::chrono::steady_clock::now()` or `clock_gettime` inside every compute handler or replay stage breaks determinism: during journal replay, live wall-clock calls return the replay time rather than the original physical time, and ad-hoc syscalls add overhead on the hot path.
- **What It Is For & Where It Fits:** `tick_event` is a 16-byte-aligned, passive time-pulse record carrying `timestamp_ns`, `delta_ns`, `skip_count`, `hardware_tsc`, and `unix_time_ns`. Upstream clock producers (such as `clock_node` in `slabflux/sys/clock_node.hpp`) allocate `tick_event` instances and push them through the runtime `TimeBus` (`core::spsc_conduit<sys::tick_event*, Cap>` in `slabflux/rte/environment.hpp`), allowing downstream compute engines (`simd_engine::on_tick` / `process_tick` in `slabflux/compute/simd_engine.hpp`) and the Journal to advance and replay physical time deterministically.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`tick_event.hpp` defines `tick_event`, a hardware-synchronized time pulse record designed to flow through the processing pipeline alongside business events and be persisted in the Journal for deterministic replay of physical time.

## 2. Data Structures & Memory Layout

### `struct alignas(16) tick_event`
16-byte aligned event structure:

| Offset | Size | Field | Description |
| :--- | :--- | :--- | :--- |
| 0 | 8 | `uint64_t timestamp_ns` | Event timestamp in nanoseconds. |
| 8 | 8 | `uint64_t delta_ns` | Elapsed time in nanoseconds since the previous tick. |
| 16 | 4 | `uint32_t skip_count` | Number of ticks dropped due to backpressure. |
| 20 | 4 | *(padding)* | Implicit alignment padding before `hardware_tsc`. |
| 24 | 8 | `uint64_t hardware_tsc` | Absolute CPU cycle counter captured via `__rdtsc`. |
| 32 | 8 | `uint64_t unix_time_ns` | Wall-clock time in nanoseconds for external consumers. |

Total size: 48 bytes (40 bytes of fields + 4 bytes internal padding + 4 bytes tail padding for `alignas(16)`).

## 3. Algorithms & Invariants
- `tick_event` is a passive data carrier with no member functions.
- Persisting `timestamp_ns`, `delta_ns`, `skip_count`, `hardware_tsc`, and `unix_time_ns` into the Journal enables exact temporal reconstruction during replay.

## 4. Public API

```cpp
namespace slabflux::sys {

    struct alignas(16) tick_event {
        uint64_t timestamp_ns;
        uint64_t delta_ns;
        uint32_t skip_count;
        uint64_t hardware_tsc;
        uint64_t unix_time_ns;
    };

}
```

## 5. Internal Dependencies
None. This header depends only on `<cstdint>`.
