# Foundation: Hashed Timing Wheels

**Header:** [`include/slabflux/core/timing_wheel.hpp`](../../../include/slabflux/core/timing_wheel.hpp)

## 1. Theoretical & Hardware Foundation

Hierarchical timing wheels schedule, cancel, and expire large numbers of timers in $O(1)$ amortized time without maintaining a heap or balanced tree:

1. **Multi-Tier Bucket Hierarchy**:
   - Modeled on Linux kernel `TVR`/`TVN` timing wheels: Tier 0 (`TVR_BITS = 8`, `TVR_SIZE = 256` buckets) covers near-term expirations (`diff < 256`) at single-tick resolution, while Tiers 1–4 (`LVL_COUNT = 5`, `TVN_BITS = 6`, `TVN_SIZE = 64` buckets each) cover exponentially coarser time horizons (`TOTAL_BUCKETS = 256 + 64 * 4 = 512`).
   - Selecting the target tier uses `std::countl_zero(diff)` from `<bit>` to compute the highest set bit in constant time without branching chains.
2. **Intrusive Doubly Linked Lists**:
   - Each event/payload embeds a `timing_node` containing `expires_tick`, `timer_next`, `timer_prev`, and `wheel_bucket` (32-bit pool indices, `END_OF_LIST = 0xFFFFFFFF`), enabling $O(1)$ head insertion and $O(1)$ unlinking on cancellation with zero per-timer heap allocations.
3. **Cascading on Tier 0 Rollover**:
   - Each `tick()` returns the head index of the current Tier 0 bucket, clears its `wheel_bucket` markers via a C++20 `std::ranges::view_interface` (`intrusive_view`), increments `current_tick_`, and—whenever `current_tick_ & TVR_MASK == 0`—cascades timers from higher tiers down into finer-grained buckets.

## 2. Grounding in Codebase

- [`include/slabflux/core/timing_wheel.hpp`](../../../include/slabflux/core/timing_wheel.hpp):
  - `slabflux::core::timing_node`: 24-byte intrusive timer metadata (`expires_tick`, `timer_next`, `timer_prev`, `wheel_bucket`, `_pad`).
  - `slabflux::core::timing_wheel<SlabAllocator, WheelSlots = 512>`:
    - Tier constants: `TVR_BITS = 8`, `TVN_BITS = 6`, `TVR_SIZE = 256`, `TVN_SIZE = 64`, `LVL_COUNT = 5`, `TOTAL_BUCKETS = 512`, `END_OF_LIST = 0xFFFFFFFF`.
    - `schedule(uint32_t node_index, uint64_t expires)`: Cancels any existing placement, computes `final_bucket` via `std::countl_zero`, and inserts at the bucket head.
    - `cancel(uint32_t node_index)`: Unlinks the node from its bucket's doubly linked list in $O(1)$ time.
    - `cascade(uint32_t bucket_offset, uint32_t index)`: Re-schedules all nodes in a coarser bucket into lower tiers.
    - `tick()`: Returns the expired list head for `current_tick_ & TVR_MASK`, clears `wheel_bucket` via `intrusive_view`, advances `current_tick_`, and cascades higher tiers on wrap-around.

## 3. References

1. Varghese, George, and Lauck, Tony. "Hashed and Hierarchical Timing Wheels: Data Structures for the Efficient Implementation of a Timer Facility", ACM SOSP, 1987.
