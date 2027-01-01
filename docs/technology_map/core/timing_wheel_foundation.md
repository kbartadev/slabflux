# Foundation: Timing Wheel ([`slabflux/core/timing_wheel.hpp`](../../../include/slabflux/core/timing_wheel.hpp))

## 1. Theoretical & Hardware Foundation
Heap-based timer queues incur `O(log N)` work per insertion and cancellation. `timing_wheel` implements a Linux-kernel-style hierarchical timing wheel with `O(1)` insertion, `O(1)` cancellation, and amortized `O(1)` tick advancement:

- **Hierarchical Tier Geometry**: Configures 5 levels (`LVL_COUNT = 5`): a root tier of `TVR_SIZE = 256` (`TVR_BITS = 8`, `TVR_MASK = 255`) buckets and 4 higher tiers of `TVN_SIZE = 64` (`TVN_BITS = 6`, `TVN_MASK = 63`) buckets each, totaling `TOTAL_BUCKETS = TVR_SIZE + (TVN_SIZE * (LVL_COUNT - 1))` = 512 buckets.
- **Intrusive Doubly-Linked Lists**: `timing_node` embeds `expires_tick`, `timer_next`, `timer_prev`, and `wheel_bucket` directly in pool-managed objects, using `END_OF_LIST = 0xFFFFFFFF` as the sentinel index. `cancel()` unlinks a node in `O(1)` without searching.
- **Constant-Time Tier Selection & Cascading**: `schedule()` computes `diff = expires - current_tick_`; if `diff >= TVR_SIZE`, it selects the target tier in `O(1)` via `std::countl_zero(diff)` from `<bit>`. `tick()` advances `current_tick_++`, returns the expired head list for the current root bucket (clearing `wheel_bucket` via a C++20 `std::ranges::view_interface` `intrusive_view`), and cascades higher-tier buckets down via `cascade()` whenever `current_tick_ & TVR_MASK == 0`.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/timing_wheel.hpp`](../../../include/slabflux/core/timing_wheel.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::timing_node`: 24-byte intrusive timer metadata (`expires_tick`, `timer_next`, `timer_prev`, `wheel_bucket`, `_pad`).
  - `slabflux::core::timing_wheel<SlabAllocator, WheelSlots = 512>`: `TVR_BITS = 8`, `TVN_BITS = 6`, `LVL_COUNT = 5`, `TOTAL_BUCKETS = 512`, `END_OF_LIST = 0xFFFFFFFF`.
  - `intrusive_view`: C++20 `std::ranges::view_interface` over intrusive `uint32_t` node indices.
  - `schedule(uint32_t node_index, uint64_t expires)`, `cancel(uint32_t node_index)`, `cascade(uint32_t bucket_offset, uint32_t index)`, `tick()`.

## 3. References
1. **Varghese, G., & Lauck, T.** (1987). *Hashed and Hierarchical Timing Wheels: Data Structures for the Efficient Implementation of a Timer Facility*. SOSP.
2. **Varghese, G.** (2004). *Network Algorithmics*. Morgan Kaufmann.
