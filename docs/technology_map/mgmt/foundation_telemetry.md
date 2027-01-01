# Foundation: Management Telemetry

**Header:** [`include/slabflux/supplemental/telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp)

## 1. Theoretical & Hardware Foundation

`telemetry.hpp` separates hot-path event counting from cold-path throughput reporting so observability does not stall compute threads:

- **Cache-Line Isolation & Relaxed Atomic Counting (`telemetry_wrapper`):** `telemetry_wrapper<InnerNode>` wraps a reference to `InnerNode` and maintains `alignas(64) std::atomic<uint64_t> processed_events_{ 0 }`. Placing the counter on its own 64-byte cache line prevents false sharing with adjacent data. `on(Event* ev)` (`SLAB_FORCE_INLINE`) increments the counter via `on_event()` using `processed_events_.fetch_add(1, std::memory_order_relaxed)`—avoiding acquire/release fences on the compute thread—and forwards `inner_.on(ev)`.
- **Decoupled Periodic Scraper (`telemetry_scraper`):** Runs on a dedicated thread (`run()`), sleeping for `std::chrono::seconds(1)` between iterations. On each tick, it invokes each registered `target.get_count()` closure, sums the counts across targets, computes events per second (`eps = current_total - last_total`), and logs the result to `std::cout` until `stop()` sets `is_running_ = false`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/supplemental/telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp)
- **Verified Symbols & Invariants (`namespace slabflux::supplemental`):**
  - `template <typename InnerNode> class telemetry_wrapper` — Holds `alignas(64) std::atomic<uint64_t> processed_events_{ 0 }`; exposes `on(Event* ev)` (`SLAB_FORCE_INLINE`), `on_event() noexcept` (`std::memory_order_relaxed`), and `get_count() const volatile noexcept`.
  - `class telemetry_scraper` — Holds `std::vector<std::function<uint64_t()>> targets_` and `bool is_running_{false}`; exposes `register_target(const telemetry_wrapper<Node>&)`, `run() noexcept`, and `stop() noexcept`.

## 3. References

1. **Sigelman, B. H., et al.** (2010). *Dapper, a Large-Scale Distributed Systems Tracing Infrastructure*. Google.
