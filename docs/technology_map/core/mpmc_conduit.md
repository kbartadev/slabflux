# SlabFlux Core: MPMC Conduit ([`mpmc_conduit.hpp`](../../../include/slabflux/core/mpmc_conduit.hpp))

## 1. Architectural Overview
Mutex-guarded queues (`std::mutex` + `std::queue`) serialize producers and consumers through kernel futexes on contention, while single-producer/single-consumer (SPSC) ring buffers cannot safely coordinate multiple concurrent writers or readers. Naive MPMC rings also suffer from false sharing between head/tail indices and payload slots, as well as ABA hazards.

In `slabflux::core`, `mpmc_conduit<T, Capacity>` provides a lock-free Multi-Producer Multi-Consumer ring buffer designed for many-to-many communication domains where traffic routing is non-deterministic—such as worker thread pools picking up background validation tasks or I/O and event routing. Built with detached sequence metadata, 64-byte cache-line-isolated head/tail markers, HugePage-backed (`mmap`/`mlock`) storage, and progressive `_mm_pause` / `std::this_thread::yield` backoff, it integrates with `managed_data` and `scoped_ptr` for pool-backed payload ownership.

## 2. Sequence Tickets
Uses centralized atomic fetch-and-add operations to distribute sequence tickets to producers and consumers. While heavier than SPSC conduits due to cache-line bouncing (RFO stalls), it provides exact chronological ordering across multiple writers.

## 3. Backoff Strategy
To prevent priority inversion and severe bus-locking, `mpmc_conduit` utilizes `_mm_pause` and progressive `std::this_thread::yield` fallbacks when a thread is stalled waiting for another producer to finish writing a payload.

## API & Symbols Reference
- `struct mpmc_lane`
- `using value_type`
- `using value_type_pod`
- `select_producer_lane()`
- `select_consumer_lane()`
- `bind_aphasic_horizon()`
- `on_conduit_full_drop()`
- `on_raw_frame()`
- `try_push()`
- `push()`
- `occupancy()`
- `approx_size()`
- `try_pop()`
- `constexpr()`
- `pop()`
- `pop_batch()`
- `push_batch()`
- `invalidate_by_ptr()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- [`slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)
