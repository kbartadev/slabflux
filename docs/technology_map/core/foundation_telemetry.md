# Foundation: Telemetry & Integrity

**Header:** [`include/slabflux/supplemental/telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp)

## 1. Theoretical & Hardware Foundation

Instrumenting hot-path event loops must not introduce mutexes, heap allocations, or cache-line contention (false sharing) with adjacent state or other threads:

1. **Cache-Line-Isolated Relaxed Counters**:
   - Placing `std::atomic<uint64_t>` on its own 64-byte cache line (`alignas(64)`) prevents false sharing with neighboring fields or threads under the MESI coherence protocol.
   - Incrementing with `std::memory_order_relaxed` (`fetch_add(1, std::memory_order_relaxed)`) emits a single atomic add without full memory fences, while `telemetry_wrapper::on(Event*)` is marked `SLAB_FORCE_INLINE` to inline the counter update directly before forwarding to `InnerNode::on(ev)`.
2. **Out-of-Band Asynchronous Scraping**:
   - A dedicated reader thread (`telemetry_scraper`) polls registered `telemetry_wrapper` instances once per second (`std::this_thread::sleep_for(std::chrono::seconds(1))`) and computes Events Per Second (EPS) from the delta between consecutive totals, keeping formatting and I/O (`std::cout`) completely off the compute threads.

## 2. Grounding in Codebase

- [`include/slabflux/supplemental/telemetry.hpp`](../../../include/slabflux/supplemental/telemetry.hpp):
  - `slabflux::supplemental::telemetry_wrapper<InnerNode>`:
    - Holds `InnerNode& inner_` and `alignas(64) std::atomic<uint64_t> processed_events_{ 0 }`.
    - `on<Event>(Event* ev)`: `SLAB_FORCE_INLINE` wrapper calling `on_event()` then `inner_.on(ev)`.
    - `on_event()`: Increments `processed_events_` with `std::memory_order_relaxed`.
    - `get_count() const volatile noexcept`: Returns `processed_events_`.
  - `slabflux::supplemental::telemetry_scraper`:
    - `register_target<Node>(const telemetry_wrapper<Node>&)`: Registers a lambda reading `target.get_count()` into `targets_`.
    - `run()`: Polls `targets_` every 1 second, computes `eps = current_total - last_total`, and prints `[SLABFLUX Telemetry] Throughput: <eps> EPS | Total: <current_total>` to `std::cout`.
    - `stop()`: Sets `is_running_ = false`.

## 3. References

1. Intel Corporation. "Intel® 64 and IA-32 Architectures Software Developer’s Manual" (Model-Specific Registers & TSC).
2. Castagnoli, G., Brauer, S., and Herrmann, M. "Optimization of Cyclic Redundancy-Check Codes", IEEE Transactions on Communications, 1993.
3. Serebryany, Dmitri, et al. "AddressSanitizer: A Fast Address Sanity Checker", USENIX ATC, 2012.
