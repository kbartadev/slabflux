# SlabFlux SYS: Telemetry Node ([`slabflux/sys/telemetry_node.hpp`](../../../include/slabflux/sys/telemetry_node.hpp))

## 1. Architectural Overview
Namespaces: `slabflux::sys`, `slabflux::io`

Recording metrics into a shared global struct or mutex-protected histogram from multiple compute threads causes severe lock contention or cache-line bouncing (false sharing), where one core's atomic counter increment invalidates the L1 cache line on every other core. Likewise, synchronous logging or `std::cout` formatting on a hot compute thread introduces microsecond-to-millisecond stalls.

`telemetry_node.hpp` separates hot-path metric recording from out-of-band reporting with a lock-free telemetry collection and reporting pair. Compute cores record relaxed atomic execution counters into their own cache-line-isolated, 64-byte-aligned `slabflux::sys::core_metrics` slots, while a dedicated observer thread runs `slabflux::io::telemetry_scraper::run_display_loop()` to sample up to 8 registered cores every second and print throughput and latency statistics to `std::cout` without interfering with compute-core L1 caches.

## 2. Data Structures & Memory Layout

### `struct alignas(64) core_metrics` (`slabflux::sys`)
Per-core atomic metric slot aligned to 64 bytes to prevent false sharing across CPU cores:
- `std::atomic<uint64_t> events_processed{0}`
- `std::atomic<uint64_t> total_latency_ns{0}`
- `std::atomic<uint64_t> min_latency_ns{0xFFFFFFFFFFFFFFFF}` (`UINT64_MAX` sentinel)
- `std::atomic<uint64_t> max_latency_ns{0}`
- `std::atomic<uint64_t> drops{0}`

Total payload: 40 bytes (5 × 8-byte atomics), padded to 64 bytes by `alignas(64)`.

### `class telemetry_scraper` (`slabflux::io`)
Holds pointers to registered per-core metric slots:
- `sys::core_metrics* targets_[8]{nullptr}` — Fixed-capacity pointer table supporting up to 8 cores.
- `size_t count_{0}` — Number of currently registered `core_metrics` instances.

## 3. Algorithms & Invariants

### Core Registration (`register_core`)
- Appends `&m` to `targets_[count_++]` while `count_ < 8`. Registrations beyond 8 cores are silently ignored.
- Callers must ensure registered `core_metrics` instances outlive `telemetry_scraper::run_display_loop()`.

### Observer Display Loop (`run_display_loop`)
1. Constructs a `std::span active_targets(targets_, count_)` view over registered cores.
2. While `running.load(std::memory_order_relaxed)` is `true`:
   - Sleeps for 1 second (`std::this_thread::sleep_for(std::chrono::seconds(1))`).
   - Iterates over `active_targets`, loading `events_processed`, `total_latency_ns`, `max_latency_ns`, and `min_latency_ns` with `std::memory_order_relaxed`.
   - For any core with `processed > 0`, computes `avg_lat = static_cast<double>(total) / static_cast<double>(processed)` (IEEE 754 `double` division) and writes `[CORE <i>] TPS: <processed> | Avg Lat: <avg_lat>ns | Min: <min>ns | Max: <max_l>ns\n` to `std::cout` (replacing the `0xFFFFFFFFFFFFFFFF` sentinel with `0`). Note that `drops` is not printed by `run_display_loop()`.
   - Sums `events_processed` across `active_targets` in a linear loop (avoiding `std::accumulate` iterator deduction issues on some GCC 14 builds) and prints `[SYSTEM] Total: <global_p>\n` when `global_p > 0`.

## 4. Public API

```cpp
namespace slabflux::sys {

    struct alignas(64) core_metrics {
        std::atomic<uint64_t> events_processed{0};
        std::atomic<uint64_t> total_latency_ns{0};
        std::atomic<uint64_t> min_latency_ns{0xFFFFFFFFFFFFFFFF};
        std::atomic<uint64_t> max_latency_ns{0};
        std::atomic<uint64_t> drops{0};
    };

}

namespace slabflux::io {

    class telemetry_scraper {
    public:
        void register_core(sys::core_metrics& m);
        void run_display_loop(std::atomic<bool>& running);
    };

}
```

## 5. Internal Dependencies
None. This header depends only on standard library headers.
