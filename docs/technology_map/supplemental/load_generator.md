# SlabFlux Supplemental: Load Generator ([`slabflux/supplemental/load_generator.hpp`](../../../include/slabflux/supplemental/load_generator.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** When measuring peak conduit throughput, performing pool allocation (`make_raw()`) inside the timed push loop couples allocator latency to conduit push latency, preventing an isolated measurement of raw conduit saturation and backpressure behavior.
- **What It Is For & Where It Fits:** `load_generator.hpp` implements a two-phase synthetic stress driver (`load_generator`) in `slabflux::supplemental` that pre-allocates all `EventType*` instances into an in-memory `std::vector` (`arm_weapon()`) before executing a tight, unthrottled O(1) push loop (`fire()`) against `target_conduit_`. Engineers use it for physical stress testing and isolating raw conduit push throughput from pool allocation overhead.

## 1. Architectural Overview
Namespace: `slabflux::supplemental`

`load_generator.hpp` implements a two-phase synthetic load generator (`load_generator`) for physical stress testing and maximum conduit saturation. By pre-allocating all event objects into an in-memory array ("magazine") prior to measurement, the firing loop executes purely as an O(1) push loop with zero pool allocation overhead during the timed window.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename ConduitType, typename AllocatorType, typename EventType> class load_generator`**:
  - `ConduitType& target_conduit_`: Reference to the conduit under test (`push(EventType*)`).
  - `AllocatorType& memory_pool_`: Reference to the slab/memory pool providing `make_raw()` and `deallocate(EventType*)`.
  - `uint32_t total_events_to_send_`: Number of events to pre-allocate and fire.
  - `std::vector<EventType*> pre_allocated_ammo_`: Contiguous vector of pre-allocated event pointers, reserved to `events_count` at construction.

## 3. Algorithms, Concurrency & Invariants
- **Phase 1 — Arming (`arm_weapon()`)**:
  - Pre-allocates `total_events_to_send_` objects via `memory_pool_.make_raw()`.
  - Throws `std::runtime_error("SLABFLUX: Memory pool exhausted during arming phase!")` if `make_raw()` returns `nullptr`.
  - Sets `ev->size_bytes = sizeof(EventType)` on each event and appends it to `pre_allocated_ammo_`.
- **Phase 2 — Firing (`fire()`)**:
  - Captures `start_time` with `std::chrono::high_resolution_clock::now()`.
  - Loops `i` from `0` to `total_events_to_send_ - 1` with manual increment:
    - Calls `target_conduit_.push(pre_allocated_ammo_[i])`.
    - On success: increments `i` and `successful_pushes`.
    - On failure (conduit full): increments `backpressure_hits` and tight-spins without sleeping to apply raw pressure.
  - Captures `end_time`, computes `ops_per_sec = successful_pushes / elapsed_seconds.count()`, and prints `Total Events Sent`, `Time Elapsed`, `Backpressure Hits`, and `THROUGHPUT` to `std::cout`.
- **Phase 3 — Cleanup (`~load_generator()`)**:
  - Iterates `pre_allocated_ammo_` and returns every pointer to `memory_pool_.deallocate(ev)`.
  - **Invariant**: Callers must ensure the consumer side of `target_conduit_` has finished accessing or drained the pointers before `~load_generator()` runs (or that `deallocate` is safe relative to consumer lifecycle).

## 4. Public API & Signatures
```cpp
namespace slabflux::supplemental {

template <typename ConduitType, typename AllocatorType, typename EventType>
class load_generator {
public:
    load_generator(ConduitType& conduit, AllocatorType& pool, uint32_t events_count);
    ~load_generator();
    void arm_weapon();
    void fire();
};

} // namespace slabflux::supplemental
```
- **`load_generator(ConduitType& conduit, AllocatorType& pool, uint32_t events_count)`**: Stores references and reserves `events_count` slots in `pre_allocated_ammo_`.
- **`~load_generator()`**: Deallocates all pointers in `pre_allocated_ammo_` back to `memory_pool_`.
- **`void arm_weapon()`**: Pre-allocates `total_events_to_send_` events; throws `std::runtime_error` on pool exhaustion.
- **`void fire()`**: Executes the timed O(1) push loop and prints throughput and backpressure statistics.

## 5. Internal Dependencies
- [`slabflux/core/physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp) (via `#include "../core/physical_layout.hpp"`)
