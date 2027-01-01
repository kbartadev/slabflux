# SlabFlux IO: Vectorized Stream Dispatcher ([`slabflux/io/vectorized_stream_dispatcher.hpp`](../../../include/slabflux/io/vectorized_stream_dispatcher.hpp))

## 1. Architectural Overview
Pushing events one-by-one across thread boundaries or into downstream engines triggers an atomic RMW / cache-line invalidation (RFO) and function-call overhead on every item, while naive per-event branching causes branch mispredictions and store-forwarding stalls. Sitting between I/O ingress stages and downstream compute `Engine`s or sharded lock-free conduits (`sharded_conduit`), `vectorized_stream_dispatcher` (in `namespace slabflux::io`) provides two compile-time-selected, zero-allocation event dispatchers that amortize synchronization and preserve cache locality by batching pointers.

The primary template (`Engine != void`) accumulates up to `BatchSize` event pointers in an `alignas(64)` inline array and flushes them as a single vector batch via `engine_.on_vector_batch()`. The `void` partial specialization (`Engine == void`) is a stateless, non-copyable 8-wide sharding dispatcher (`dispatch_8_wide`) that partitions an 8-element `raw_batch` into power-of-two `LanesCount` stack buckets using cache-line-shifted pointer bits and issues a single `push_batch()` per active lane.

## 2. Data Structures, Memory Layout & Alignment

### Primary Template: `vectorized_stream_dispatcher<EventType, BatchSize, Engine>`
```cpp
template <typename EventType, std::size_t BatchSize = 16, typename Engine = void>
class alignas(64) vectorized_stream_dispatcher
```
- **Private Fields:**
  - `Engine& engine_`
  - `EventType* batch_[BatchSize]`
  - `std::size_t count_{0}`

### Partial Specialization: `vectorized_stream_dispatcher<EventType, LanesCount, void>`
```cpp
template <typename EventType, std::size_t LanesCount>
class alignas(64) vectorized_stream_dispatcher<EventType, LanesCount, void>
```
- **Compile-Time Constraints:** `static_assert((LanesCount & (LanesCount - 1)) == 0, "LanesCount must be power-of-two");`
- **Constants:** `static constexpr uint64_t LANE_MASK = LanesCount - 1;` (private)
- **Stack Scratch Buffers in `dispatch_8_wide`:** `alignas(64) EventType* lane_buckets[LanesCount][8]` and `alignas(64) std::size_t lane_counts[LanesCount] = {0}`.

## 3. Algorithms, Concurrency & Invariants
1. **Engine Batching (`push` / `flush`):**
   - `push(ev)` appends `ev` to `batch_` and invokes `flush()` when `count_ == BatchSize` (`SL_EXPECT_FALSE`).
   - `flush()` invokes `engine_.on_vector_batch(const_cast<const EventType**>(batch_), count_)` when `count_ > 0` and resets `count_ = 0`.
2. **8-Wide Branchless Sharding (`dispatch_8_wide`):**
   - **Phase 1 (Grouping):** Unrolls over `i = 0..7` (`#pragma unroll`). Computes `target_lane_id = (reinterpret_cast<uint64_t>(raw_batch[i]) >> 6) & LANE_MASK` (using cache-line-shifted pointer bits) and appends `raw_batch[i]` to `lane_buckets[target_lane_id]`.
   - **Phase 2 (Vector Burst Push):** Iterates `lane = 0..LanesCount - 1`. Only lanes with `count_to_push > 0` invoke `sharded_conduit.get_lane(lane).push_batch(lane_buckets[lane], count_to_push)`, minimizing inter-core cache-line invalidation (RFO).
   - **Overflow Handling:** If `pushed < count_to_push` (`__builtin_expect(..., 0)`), iterates `k = pushed..count_to_push - 1` and invokes `sharded_conduit.on_lane_overflow(lane_buckets[lane][k])` if `sharded_conduit` defines `on_lane_overflow`.

## 4. Public API & Signatures

### Primary Template (`Engine != void`)
- `explicit vectorized_stream_dispatcher(Engine& engine) noexcept`
- `SLAB_FORCE_INLINE void push(EventType* ev) noexcept`
- `SLAB_FORCE_INLINE void flush() noexcept`

### Partial Specialization (`Engine == void`)
- `explicit vectorized_stream_dispatcher() noexcept = default`
- `~vectorized_stream_dispatcher() noexcept = default`
- `vectorized_stream_dispatcher(const vectorized_stream_dispatcher&) = delete`
- `vectorized_stream_dispatcher& operator=(const vectorized_stream_dispatcher&) = delete`
- `SLAB_HOT void dispatch_8_wide(EventType** raw_batch, auto& sharded_conduit) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
