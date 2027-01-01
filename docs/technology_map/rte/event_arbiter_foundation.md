# Foundation: Event Arbiter ([`slabflux/rte/event_arbiter.hpp`](../../../include/slabflux/rte/event_arbiter.hpp))

## 1. Theoretical & Hardware Foundation
Standard message brokers often merge heterogeneous event streams into heap-allocated priority queues (`std::priority_queue`), incurring $O(\log N)$ rebalancing overhead and dynamic memory traffic. In a deterministic sub-microsecond runtime, the `event_arbiter` replaces dynamic priority sorting with a statically synthesized, fixed-order polling trace over three typed conduits (`AdminBus`, `TimeBus`, `DataBus`), achieving $O(1)$ per-poll arbitration with zero heap allocation.

- **Static Hierarchical Polling:** The compiler inlines the `pop()` calls of the Admin, Time, and Data conduits in a fixed sequential order, keeping control flow flat and predictable for the CPU front-end.
- **Control-Plane Priority & 5-Strike Gating:** Administrative/control events and temporal ticks are always checked before raw data frames. A local counter (`admin_empty_strike_`) tracks consecutive empty polls on `AdminBus`; `DataBus` is polled only once `admin_empty_strike_ >= 5`, ensuring high-frequency data traffic cannot starve control-plane handling.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/rte/event_arbiter.hpp`](../../../include/slabflux/rte/event_arbiter.hpp)
- **Namespace:** `slabflux::rte`
- **Verified Symbols & Behavior:**
  - `template<typename AdminBus, typename TimeBus, typename DataBus> class event_arbiter`: Holds references `admin_`, `time_`, `data_` and `uint32_t admin_empty_strike_{ 0 }`.
  - `SLAB_FORCE_INLINE void* poll_next(uint8_t& out_type) noexcept`:
    1. Polls `admin_.pop()`: if non-null, resets `admin_empty_strike_ = 0`, sets `out_type = 0`, and returns the event pointer.
    2. Otherwise increments `admin_empty_strike_++`.
    3. Polls `time_.pop()`: if non-null, sets `out_type = 1`, and returns the event pointer.
    4. If `admin_empty_strike_ >= 5`, polls `data_.pop()`: if non-null, sets `out_type = 2`, and returns the event pointer.
    5. Returns `nullptr` if no channel yields an event.

## 3. References
1. **LMAX Exchange**. (2011). *The LMAX Architecture*. (Deterministic event scheduling and multi-channel input handling).
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*. (Branch prediction limits and flat control flow).
3. **Bakhvalov, A.** (2022). *Performance Analysis and Tuning on Modern CPUs*.
