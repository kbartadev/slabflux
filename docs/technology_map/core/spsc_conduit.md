# SlabFlux Core: SPSC Conduit ([`spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp))

## 1. Architectural Overview
Standard mutex-guarded queues (`std::queue` paired with `std::mutex`) introduce kernel futex contention and priority inversion, while naive lock-free ring buffers place `head` and `tail` cursors on the same cache line—triggering MESI false sharing—and rely on expensive integer division (`%`) for index wrapping.

`slabflux::core::spsc_conduit` is a wait-free, cache-line-isolated Single-Producer Single-Consumer ring buffer designed to pass memory ownership across thread boundaries at bare-metal speeds, operating on raw pointers and fixed-size descriptors across dedicated core-to-core wires. It serves as the primary runtime transport bus in `rte/environment.hpp` (`NetBus`, `ShieldConduit`, `TimeBus`, `AdminBus`, `NackBus`), `rte/flow_controller.hpp`, and `rte/event_arbiter.hpp`, fitting strict 1:1 thread boundaries where non-blocking `try_push()` backpressure is required.

## 2. Zero-Contention Geometry
Traditional ring buffers suffer from False Sharing due to the `head` and `tail` atomic cursors residing on the same cache line.
- In `spsc_conduit`, the `head` and `tail` cursors are physically separated by `alignas(64)` padding (mapping to `std::hardware_constructive_interference_size`).
- This eliminates MESI protocol invalidation storms (RFO stalls) when the producer and consumer threads run on different physical cores.

## 3. Power-of-Two Masking
The conduit capacity must be explicitly defined as a power of two at compile time (e.g., `Capacity = 65536`).
- This replaces the expensive modulo (`DIV`) instruction with a single-cycle bitwise `AND` mask (`index & (Capacity - 1)`).
- Ensures that cursor wrapping logic introduces zero branching or pipeline stalls.

## 4. Relaxed Memory Semantics & Backpressure
- Updates to physical index positions are driven via `std::memory_order_relaxed` internally.
- Synchronizing `acquire` and `release` fences are used strictly at the structural boundary, avoiding global sequential consistency fences.
- **Backpressure**: The `try_push()` operation rejects pointer ingestion directly in O(1) latency when capacity matches the opposing read counter.
- This allows the upstream pipeline to instantly route dropped packets to an Aphasic Horizon or Teleological Agnosia sinkhole rather than blocking execution ports.

## API & Symbols Reference
- `concept ConduitElement`
- `using value_type`
- `using value_type_pod`
- `on_raw_frame()`
- `attach_fault_reporter()`
- `on_conduit_full_drop()`
- `constexpr()`
- `try_pop()`
- `peek()`
- `pop()`
- `pop_batch()`
- `push_batch()`
- `revert_batch()`
- `invalidate_by_ptr()`
- `occupancy()`
- `approx_size()`

## Internal Dependencies
- [`slabflux/core/alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp)
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
