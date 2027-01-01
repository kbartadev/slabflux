# SlabFlux RTE: Event Arbiter ([`event_arbiter.hpp`](../../../include/slabflux/rte/event_arbiter.hpp))

## 1. Architectural Overview
General-purpose event loops often merge all event classes into a single heap-allocated priority queue (such as `std::priority_queue`), incurring `O(log N)` sorting overhead, dynamic allocations, and pointer chasing on every push and pop, or else risk starving control-plane commands under a flood of data-plane packets.

In `slabflux::rte`, `event_arbiter` replaces this with a statically resolved, metaprogrammed `O(1)` three-tier priority scheduler used by `active_environment` (`run_compute()`) to poll three separate lock-free conduits: `AdminBus` (priority 0), `TimeBus` (priority 1), and `DataBus` (priority 2). Its `poll_next()` method enforces a 5-strike anti-starvation rule (`admin_empty_strike_ >= 5`) before polling `DataBus`, ensuring control-plane and temporal tick events cannot be locked out by sustained data ingress. Operating as a non-owning reference wrapper over the three caller-managed conduits (`AdminBus&`, `TimeBus&`, `DataBus&`), `event_arbiter` performs zero heap allocations and executes single-consumer polling with `SLAB_FORCE_INLINE` and `noexcept`. Use `event_arbiter` whenever a single-consumer compute loop must arbitrate between control, timer, and data conduits with bounded latency.

## 2. Data Structures, Memory Layout & Alignment
- `template<typename AdminBus, typename TimeBus, typename DataBus> class event_arbiter`
  - `AdminBus& admin_;` — Reference to highest-priority administrative/control conduit.
  - `TimeBus& time_;` — Reference to high-priority temporal tick conduit (timeout evaluation).
  - `DataBus& data_;` — Reference to normal-priority raw data conduit.
  - `uint32_t admin_empty_strike_{ 0 };` — Consecutive empty-admin-poll counter enforcing the 5-strike anti-starvation rule.

## 3. Algorithms, Concurrency & Invariants
- **Synthesized Hierarchical Polling (`poll_next`)**:
  Evaluates conduits in strict priority order on each call:
  1. **Admin / Control (Priority 0)**: Polls `admin_.pop()`. If an event is present, resets `admin_empty_strike_ = 0`, sets `out_type = 0`, and returns the event pointer immediately.
  2. **Strike Increment**: If `admin_` is empty, increments `admin_empty_strike_++`.
  3. **Temporal Ticks (Priority 1)**: Polls `time_.pop()`. If an event is present, sets `out_type = 1` and returns the event pointer.
  4. **Data Frames (Priority 2, Subject to 5-Strike Rule)**: Only polls `data_.pop()` if `admin_empty_strike_ >= 5`. If an event is present, sets `out_type = 2` and returns the event pointer.
  5. **Idle**: Returns `nullptr` if all eligible channels are empty.
- **Starvation Prevention (The 5-Strike Rule)**:
  - Guarantees that a continuous flood of data-plane packets cannot lock out control-plane commands or liveness/configuration updates.
  - Note: Once `admin_empty_strike_` reaches `>= 5` and `admin_` remains empty, `data_.pop()` is eligible on every subsequent poll until an `admin_` event arrives and resets `admin_empty_strike_` to `0`.

## 4. Public API & Signatures
- `template<typename AdminBus, typename TimeBus, typename DataBus> class event_arbiter`
  - `explicit event_arbiter(AdminBus& a, TimeBus& t, DataBus& d) noexcept`
  - `SLAB_FORCE_INLINE void* poll_next(uint8_t& out_type) noexcept`
    - **Parameters**: `out_type` — output reference set to `0` (`ADMIN_TYPE`), `1` (`TICK_TYPE`), or `2` (`DATA_TYPE`) when an event is reaped.
    - **Returns**: `void*` pointer to the reaped event, or `nullptr` if no eligible channel has an event.

## 5. Internal Dependencies
- [`slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
