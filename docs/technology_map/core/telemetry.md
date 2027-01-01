# SlabFlux Core: Telemetry ([`telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp))

## 1. Architectural Overview
`telemetry.hpp` (in `namespace slabflux::supplemental`) provides low-overhead, lock-free throughput observability for SlabFlux event-processing nodes without disturbing compute-thread latency. Instrumenting high-throughput event loops with mutex-guarded counters, logging, or synchronous I/O stalls the compute thread and introduces lock contention, while sharing unpadded atomic counters across worker threads and scrapers causes L1 cache-line bouncing (false sharing).

To decouple hot-path event counting from out-of-band throughput reporting, `telemetry_wrapper` wraps any processing node exposing `on(Event*)` with a 64-byte-aligned, relaxed atomic counter, while `telemetry_scraper` polls registered wrappers once per second from a dedicated I/O thread to report Events Per Second (EPS) and total counts to `std::cout`.

## 2. Data Structures, Memory Layout & Alignment
- `template <typename InnerNode> class telemetry_wrapper`:
  - `InnerNode& inner_`: Reference to the wrapped business-logic node.
  - `alignas(64) std::atomic<uint64_t> processed_events_{ 0 }`: Counter isolated on its own 64-byte L1 cache line to eliminate false sharing with adjacent data or other threads.
- `class telemetry_scraper`:
  - `std::vector<std::function<uint64_t()>> targets_`: Type-erased reader callbacks bound to registered `telemetry_wrapper` instances.
  - `bool is_running_{false}`: Loop control flag for `run()` / `stop()`.

## 3. Algorithms, Concurrency & Invariants
- **Hot-Path Event Interception (`telemetry_wrapper::on`)**:
  - Marked `SLAB_FORCE_INLINE` so the compiler inlines the wrapper around `inner_.on(ev)`.
  - Calls `on_event()`, which executes `processed_events_.fetch_add(1, std::memory_order_relaxed)`—avoiding locks and sequential-consistency barriers.
  - Forwards `ev` to `inner_.on(ev)`.
- **Out-of-Band Scraping (`telemetry_scraper::run`)**:
  - Sleeps for `std::chrono::seconds(1)` per iteration while `is_running_` is `true`.
  - Sums `get_count()` across all `targets_`, computes `eps = current_total - last_total` (Events Per Second), updates `last_total`, and writes `[SLABFLUX Telemetry] Throughput: <eps> EPS | Total: <current_total>\n` to `std::cout`.
  - `stop()` sets `is_running_ = false` to terminate the scraper loop after the current sleep interval.
  - Note: Registered `telemetry_wrapper` instances must outlive the `telemetry_scraper` because `register_target` captures `[&target]` by reference.

## 4. Public API & Signatures
```cpp
namespace slabflux::supplemental {
    template <typename InnerNode>
    class telemetry_wrapper {
    public:
        explicit telemetry_wrapper(InnerNode& inner);

        template <typename Event>
        SLAB_FORCE_INLINE void on(Event* ev);

        inline void on_event() noexcept;
        [[nodiscard]] uint64_t get_count() const volatile noexcept;
    };

    class telemetry_scraper {
    public:
        template <typename Node>
        void register_target(const telemetry_wrapper<Node>& target);

        void run() noexcept;
        void stop() noexcept;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
