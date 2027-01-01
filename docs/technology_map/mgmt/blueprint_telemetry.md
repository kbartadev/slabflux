# Blueprint: Management Telemetry

**Header:** [`include/slabflux/supplemental/telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp)

## 1. Architectural Role
`slabflux::supplemental` provides out-of-band event-throughput instrumentation (`telemetry_wrapper` and `telemetry_scraper`). It isolates per-node `std::atomic<uint64_t>` counters on dedicated 64-byte cache lines so a background scraper thread can compute Events Per Second (EPS) without locking the compute path.

## 2. Core Components & API Quick-Reference

### `template <typename InnerNode> class telemetry_wrapper`
- **State:** `InnerNode& inner_`, `alignas(64) std::atomic<uint64_t> processed_events_{0}`
- **Constructor:** `explicit telemetry_wrapper(InnerNode& inner)`
- **Methods:**
  - `template <typename Event> SLAB_FORCE_INLINE void on(Event* ev)` — Increments `processed_events_` via `on_event()` and forwards to `inner_.on(ev)`.
  - `inline void on_event() noexcept` — Executes `processed_events_.fetch_add(1, std::memory_order_relaxed)`.
  - `[[nodiscard]] uint64_t get_count() const volatile noexcept` — Returns `processed_events_`.

### `class telemetry_scraper`
- **Methods:**
  - `template <typename Node> void register_target(const telemetry_wrapper<Node>& target)` — Captures `&target` in `targets_` (`std::vector<std::function<uint64_t()>>`).
  - `void run() noexcept` — Loops while `is_running_` is true, sleeps `1` second (`std::this_thread::sleep_for(std::chrono::seconds(1))`), sums `get_count()` across all registered targets, computes `eps = current_total - last_total`, and prints `[SLABFLUX Telemetry] Throughput: <eps> EPS | Total: <current_total>` to `std::cout`.
  - `void stop() noexcept` — Sets `is_running_ = false`.

## 3. Integration & Constraints
- **Cache-Line Isolation:** `processed_events_` is `alignas(64)` to prevent false sharing between the compute thread incrementing the counter and the scraper thread reading it.
- **Lifetime:** `telemetry_scraper::register_target` stores a reference (`[&target]`) to each `telemetry_wrapper`; registered wrappers must outlive `telemetry_scraper::run()`.
- **Header:** [`include/slabflux/supplemental/telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp)
- **Dependencies:** `slabflux/core.hpp`, `slabflux/core/hot_path_alignment.hpp`
