# SlabFlux Core: Hashed Timing Wheel ([`timing_wheel.hpp`](../../../include/slabflux/core/timing_wheel.hpp))

## 1. Architectural Overview
`timing_wheel` (in `namespace slabflux::core`) implements a Linux-kernel-style 5-level hierarchical cascading timing wheel for high-volume, tick-driven timeout management over slab-backed entities. Standard tree- or heap-based timers (`std::map`, `std::priority_queue`) incur $O(\log N)$ insertion and cancellation complexity plus dynamic node allocations, degrading predictably as active timer counts grow.

By embedding intrusive doubly-linked list metadata (`timing_node`) directly inside slab-allocated objects indexed by `uint32_t` pool IDs, `timing_wheel` achieves $O(1)$ timer scheduling and cancellation without heap allocations. Domain pipelines such as `causal_backbone` and `moe_spark` call `schedule()` and `tick()` to enforce request budgets and timeouts, while `telemetry_gateway` reads `get_current_tick()` for observability.

## 2. Data Structures, Memory Layout & Alignment
- `struct timing_node` (24 bytes):
  - `uint64_t expires_tick{ 0 }`: Absolute expiration tick.
  - `uint32_t timer_next{ 0xFFFFFFFF }`: Pool index of next node in bucket list (`END_OF_LIST` if tail).
  - `uint32_t timer_prev{ 0xFFFFFFFF }`: Pool index of previous node in bucket list (`END_OF_LIST` if head).
  - `uint32_t wheel_bucket{ 0xFFFFFFFF }`: Current bucket index (`END_OF_LIST` when unscheduled).
  - `uint32_t _pad{ 0 }`: Explicit padding for 24-byte alignment.
- `template <typename SlabAllocator, uint32_t WheelSlots = 512> class timing_wheel`:
  - **Hierarchical Tier Constants**:
    - `TVR_BITS = 8`, `TVR_SIZE = 256`, `TVR_MASK = 255` (Tier 0 root ring).
    - `TVN_BITS = 6`, `TVN_SIZE = 64`, `TVN_MASK = 63` (Tiers 1–4).
    - `LVL_COUNT = 5` (5 hierarchical levels).
    - `TOTAL_BUCKETS = TVR_SIZE + (TVN_SIZE * (LVL_COUNT - 1))` (`256 + 256 = 512` buckets).
    - `static constexpr uint32_t END_OF_LIST = 0xFFFFFFFF`.
  - **Fields**:
    - `std::array<uint32_t, TOTAL_BUCKETS> buckets_`: Array of bucket head indices, initialized to `END_OF_LIST`.
    - `uint64_t current_tick_{ 0 }`: Current global tick counter.
    - `SlabAllocator& memory_pool_`: Reference to the slab allocator resolving `uint32_t` indices via `get_by_index()`.
  - `struct intrusive_view : std::ranges::view_interface<intrusive_view>`: C++20 range view with a `std::forward_iterator_tag` `iterator` yielding `uint32_t` node indices along `timer_next`.

## 3. Algorithms, Concurrency & Invariants
- **O(1) Cancellation (`cancel`)**: Resolves `node_index` via `memory_pool_.get_by_index(node_index)`. If unscheduled (`wheel_bucket == END_OF_LIST`), returns immediately. Otherwise unlinks from `timer_prev` / `buckets_[bucket]` and `timer_next` in O(1), and resets `wheel_bucket`, `timer_next`, and `timer_prev` to `END_OF_LIST`.
- **O(1) Insertion (`schedule`)**:
  - If already scheduled (`wheel_bucket != END_OF_LIST`), cancels the existing entry first.
  - Computes `diff = expires - current_tick_`.
  - If `diff < TVR_SIZE` (`256`), selects Tier 0 bucket `expires & TVR_MASK`.
  - Otherwise uses `std::countl_zero(diff)` to compute `shift = 64 - std::countl_zero(diff)` and `level = std::min((shift - TVR_BITS + TVN_BITS - 1) / TVN_BITS, LVL_COUNT - 1)` in constant time without `if-else` chains, placing the node into `TVR_SIZE + (level - 1) * TVN_SIZE + ((expires >> (TVR_BITS + (level - 1) * TVN_BITS)) & TVN_MASK)`.
  - Performs intrusive head insertion into `buckets_[final_bucket]`.
- **Hierarchical Cascade & Tick (`tick`, `cascade`)**:
  - `tick()` extracts `expired_head = buckets_[current_tick_ & TVR_MASK]`, clears the bucket, and resets `wheel_bucket = END_OF_LIST` on every node in `intrusive_view{ expired_head, memory_pool_ }`.
  - Increments `current_tick_`. When `(current_tick_ & TVR_MASK) == 0` (Tier 0 rollover), cascades higher tiers (`n = 1 .. LVL_COUNT - 1`) via `cascade()`, stopping as soon as a tier's index `l_idx != 0`.
  - `cascade()` drains a higher-tier bucket and re-inserts each node via `schedule(curr, node->expires_tick)` into a lower, finer-grained tier.
  - `tick()` returns `expired_head` (`END_OF_LIST` if no timers expired on that tick).

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    struct timing_node {
        uint64_t expires_tick{ 0 };
        uint32_t timer_next{ 0xFFFFFFFF };
        uint32_t timer_prev{ 0xFFFFFFFF };
        uint32_t wheel_bucket{ 0xFFFFFFFF };
        uint32_t _pad{ 0 };
    };

    template <typename SlabAllocator, uint32_t WheelSlots = 512>
    class timing_wheel {
    public:
        static constexpr uint32_t END_OF_LIST = 0xFFFFFFFF;

        explicit timing_wheel(SlabAllocator& pool);
        void cancel(uint32_t node_index) noexcept;
        void schedule(uint32_t node_index, uint64_t expires) noexcept;
        uint32_t cascade(uint32_t bucket_offset, uint32_t index) noexcept;
        uint32_t tick() noexcept;
    };
}
```
