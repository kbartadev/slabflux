# SlabFlux RTE: Flow Controller ([`flow_controller.hpp`](../../../include/slabflux/rte/flow_controller.hpp))

## 1. Architectural Overview
In an asynchronous event-driven system, when network ingress delivers frames faster than downstream compute logic can drain them, lock-free conduits absorb traffic until saturation (buffer bloat), causing unbounded queuing latency or dropped packets. Naive single-threshold checks oscillate rapidly around the limit, creating noisy backpressure thrashing.

Within `slabflux::rte`, `flow_controller` is a type-safe, `O(1)` deterministic hysteresis congestion manager designed to throttle ingress at the hardware boundary before conduits saturate. It observes a conduit's `approx_size()` against compile-time watermarks—defaulting to `integral_control_loop` with an 80% `UPPER_SET_POINT` and 40% `LOWER_SET_POINT`—and publishes an advisory `is_congested()` state by decoupling conduit observation from the statically resolved `ControlLoop::evaluate` policy. Both `flow_controller` and its internal `std::atomic<bool> is_congested_` flag are `alignas(64)` cache-line aligned to prevent false sharing between the ingress thread updating backpressure state and readers polling `is_congested()`. Ingress stages poll `check_backpressure()` or `is_congested()` to throttle data-plane intake, while control-plane traffic on a separate `AdminBus` remains unaffected. Use `flow_controller` at the ingress boundary of any bounded lock-free conduit that requires stable backpressure signaling without oscillation.

## 2. Data Structures, Memory Layout & Alignment
- `template <std::size_t Capacity> struct integral_control_loop` — Stateless policy struct computing static compile-time watermarks:
  - `static constexpr size_t UPPER_SET_POINT = (Capacity * 80) / 100;` (80% high watermark)
  - `static constexpr size_t LOWER_SET_POINT = (Capacity * 40) / 100;` (40% low watermark)
- `template<typename Conduit, std::size_t Capacity, typename ControlLoop = integral_control_loop<Capacity>> class alignas(64) flow_controller`
  - `Conduit& monitored_conduit_;` — Non-owning reference to the monitored conduit (must expose `approx_size()`).
  - `alignas(64) std::atomic<bool> is_congested_{ false };` — Cache-line isolated congestion flag.

## 3. Algorithms, Concurrency & Invariants
- **Hysteresis Loop (`integral_control_loop::evaluate`)**:
  Prevents rapid micro-toggling around a single threshold:
  - If `SL_EXPECT_FALSE(load >= UPPER_SET_POINT)` (80% capacity): transitions to `true` (congested / backpressure active).
  - Else if `load < LOWER_SET_POINT` (below 40% capacity): transitions to `false` (congestion cleared).
  - Otherwise (`LOWER_SET_POINT <= load < UPPER_SET_POINT`): preserves `current_state`.
- **Backpressure Evaluation (`check_backpressure`)**:
  1. Reads `current_load = monitored_conduit_.approx_size()`.
  2. Loads `is_congested_.load(std::memory_order_relaxed)` and delegates to `ControlLoop::evaluate(current_load, ...)`.
  3. Stores `next_state` via `is_congested_.store(next_state, std::memory_order_relaxed)` and returns `next_state`.
- **Memory Ordering**: Uses `std::memory_order_relaxed` for `is_congested_` loads and stores, treating congestion state as an advisory single-boolean telemetry/throttling signal with no dependent memory publication.
- **Control-Plane Isolation**: Control-plane messages (such as failover commands) bypass data-plane flow control when routed over a separate `AdminBus`.

## 4. Public API & Signatures
In `namespace slabflux::rte`:
- `template <std::size_t Capacity> struct integral_control_loop`
  - `static constexpr size_t UPPER_SET_POINT`
  - `static constexpr size_t LOWER_SET_POINT`
  - `SLAB_FORCE_INLINE static bool evaluate(size_t load, bool current_state) noexcept`
- `template<typename Conduit, std::size_t Capacity, typename ControlLoop = integral_control_loop<Capacity>> class alignas(64) flow_controller`
  - `explicit flow_controller(Conduit& conduit) noexcept`
  - `SLAB_HOT bool check_backpressure() noexcept`
  - `[[nodiscard]] inline bool is_congested() const noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
