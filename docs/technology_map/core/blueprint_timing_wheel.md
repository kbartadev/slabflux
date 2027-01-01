# Blueprint: Hashed Timing Wheels

**Header:** [`include/slabflux/core/timing_wheel.hpp`](../../../include/slabflux/core/timing_wheel.hpp)

## 1. Architectural Role
`timing_wheel` provides an O(1) hierarchical timer scheduler inspired by Linux kernel timer wheels, replacing tree-based priority queues (`std::priority_queue`) to schedule and cancel large numbers of timeouts without sorting or dynamic heap allocation.

## 2. Core Components & API Quick-Reference
- **`struct timing_node`** (`namespace slabflux::core`)
  - 24-byte intrusive timer metadata embedded in pool-managed event payloads:
    - `uint64_t expires_tick{0}`
    - `uint32_t timer_next{0xFFFFFFFF}`, `timer_prev{0xFFFFFFFF}`, `wheel_bucket{0xFFFFFFFF}`, `_pad{0}`.
- **`template <typename SlabAllocator, uint32_t WheelSlots = 512> class timing_wheel`** (`namespace slabflux::core`)
  - Hierarchical bucket layout: `TVR_BITS = 8` (`TVR_SIZE = 256`), `TVN_BITS = 6` (`TVN_SIZE = 64`), `LVL_COUNT = 5`, `TOTAL_BUCKETS = 512`. Sentinel `END_OF_LIST = 0xFFFFFFFF`.
  - `explicit timing_wheel(SlabAllocator& pool)` — Initializes all buckets to `END_OF_LIST`.
  - `void schedule(uint32_t node_index, uint64_t expires) noexcept` — O(1) insertion. Cancels any prior registration, selects tier via `std::countl_zero(expires - current_tick_)`, and inserts at the bucket head.
  - `void cancel(uint32_t node_index) noexcept` — O(1) doubly-linked list unlink and state reset.
  - `uint32_t cascade(uint32_t bucket_offset, uint32_t index) noexcept` — Re-schedules all nodes in a higher-tier bucket into lower tiers.
  - `uint32_t tick() noexcept` — Extracts `expired_head` from the current Tier-0 bucket (`current_tick_ & TVR_MASK`), clears `wheel_bucket` on expired nodes using `intrusive_view` (`std::ranges::view_interface`), increments `current_tick_`, and cascades higher tiers on Tier-0 rollover.

## 3. Integration & Constraints
- **Allocator Contract**: `SlabAllocator` must implement `get_by_index(uint32_t)` returning a pointer to an object containing `expires_tick`, `timer_next`, `timer_prev`, and `wheel_bucket` members.
- **Clock Driving**: `timing_wheel` does not read hardware clocks directly; the caller advances time by invoking `tick()` and iterating the returned `expired_head` list via `timer_next`.
- **Concurrency**: Single-threaded / thread-local by design; no internal locking or atomics.
- **Header**: [`include/slabflux/core/timing_wheel.hpp`](../../../include/slabflux/core/timing_wheel.hpp).
