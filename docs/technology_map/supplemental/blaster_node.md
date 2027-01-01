# SlabFlux Supplemental: Blaster Node ([`slabflux/supplemental/blaster_node.hpp`](../../../include/slabflux/supplemental/blaster_node.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Benchmarking lock-free conduits and wait-free object pools with naive test loops that allocate events on the heap or invoke syscalls inside the timed loop distorts throughput measurements with allocator contention and kernel overhead, masking true conduit backpressure and ring saturation behavior.
- **What It Is For & Where It Fits:** `blaster_node.hpp` provides a zero-allocation benchmark driver (`blaster_node`) in `slabflux::supplemental` that continuously pulls `EventType` instances from a wait-free `PoolType` and pushes them into a `ConduitType` until `target_events_` are submitted. Engineers use it in throughput benchmarks and stress harnesses to saturate a conduit, count `backpressure_hits`, and measure sustained operations per second.

## 1. Architectural Overview
Namespace: `slabflux::supplemental`

`blaster_node.hpp` implements a zero-allocation, hot-path benchmark driver (`blaster_node`) designed to saturate a `ConduitType` from a wait-free `PoolType`. It measures sustained event injection throughput and conduit/pool backpressure without syscalls or dynamic heap allocations inside the hot loop.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename PoolType, typename ConduitType, typename EventType> class blaster_node`**:
  - `PoolType& pool_`: Reference to the wait-free slab/object pool supplying `EventType` instances via `pool_.template make<EventType>()`.
  - `ConduitType& target_conduit_`: Reference to the target lock-free conduit accepting raw `EventType*` pointers via `push(ev.get())`.
  - `uint64_t target_events_`: Target number of successful event submissions before stopping.
  - `bool is_running_{ false }`: Execution flag checked on every iteration and cleared by `stop()` or loop completion.

## 3. Algorithms, Concurrency & Invariants
- **Hot-Path Injection Loop (`run()`)**:
  1. Sets `is_running_ = true`, initializes `successful_pushes = 0` and `backpressure_hits = 0`, and records `start_time` with `std::chrono::high_resolution_clock::now()`.
  2. Loops while `is_running_ && successful_pushes < target_events_`:
     - **O(1) Pool Allocation**: Calls `auto ev = pool_.template make<EventType>()`. If `!ev` (`[[unlikely]]`), increments `backpressure_hits` and retries immediately (`continue`).
     - **O(1) Conduit Submission**: Calls `target_conduit_.push(ev.get())`.
       - On success: calls `ev.release()` to transfer ownership of the raw pointer to the consumer at the other end of `target_conduit_`, and increments `successful_pushes`.
       - On failure (conduit ring full): increments `backpressure_hits`. The RAII smart pointer (`ev`, e.g., `event_ptr`) goes out of scope and automatically returns the slot to `pool_` at zero cost.
  3. Records `end_time`, sets `is_running_ = false`, computes elapsed seconds and `ops_per_sec = successful_pushes / elapsed_seconds.count()`, and prints a summary report (`Total Events Sent`, `Time Elapsed`, `Backpressure Hits`, `THROUGHPUT`) to `std::cout`.
- **Ownership Invariant**: Memory ownership transfers strictly on `target_conduit_.push(ev.get()) == true` via `ev.release()`. Failed pushes never leak pool slots because RAII destruction reclaims `ev`.

## 4. Public API & Signatures
```cpp
namespace slabflux::supplemental {

template <typename PoolType, typename ConduitType, typename EventType>
class blaster_node {
public:
    blaster_node(PoolType& pool, ConduitType& conduit, uint64_t num_events_to_blast);
    void run() noexcept;
    void stop() noexcept;
};

} // namespace slabflux::supplemental
```
- **`blaster_node(PoolType& pool, ConduitType& conduit, uint64_t num_events_to_blast)`**: Binds the pool, target conduit, and target event count.
- **`void run() noexcept`**: Executes the full benchmark sequence and prints throughput metrics to `std::cout`.
- **`void stop() noexcept`**: Sets `is_running_ = false` to terminate `run()` early.

## 5. Internal Dependencies
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp) (via `#include "../core.hpp"`)
