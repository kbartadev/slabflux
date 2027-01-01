# SlabFlux Core: MPMC Sharded Conduit ([`mpmc_sharded_conduit.hpp`](../../../include/slabflux/core/mpmc_sharded_conduit.hpp))

## 1. Architectural Overview
A single lock-free MPMC ring queue bottlenecks at 16+ logical cores because all threads contend on the same central sequence ticket, saturating the CPU interconnect with Read-For-Ownership (RFO) cache-line invalidation stalls. Standard OS-allocated ring buffers also suffer from TLB misses and swapping jitter, while mixing atomic sequence metadata with payload data pollutes the L1-D cache.

`mpmc_sharded_conduit` in `slabflux::core` addresses these bottlenecks by dynamically splitting traffic across multiple parallel hugepage-backed Vyukov hardware lanes using thread-local CPU affinity (`sched_getcpu()`), decoupling sequence metadata from payload arrays. It is used by `slabflux::automation::detail::conduit_proxy` and high-concurrency IPC or cross-core pipelines where horizontal scaling across many cores outweighs strict global total ordering.

## 2. Thread-Local Affinity
Threads dynamically select their lane using sticky routing based on physical topology (`sched_getcpu()`). This ensures operations remain strictly on locally-attached memory channels.

## 3. High-Throughput Matrix Routing
When scaling past 16+ logical cores, single-ring MPMC conduits inevitably bottle-neck on the central sequence ticket. The sharded conduit completely flattens this curve, achieving near-perfect horizontal scaling at the expense of strict total global ordering.

## API & Symbols Reference
- `struct mpmc_lane`
- `using value_type`
- `using value_type_pod`
- `select_producer_lane()`
- `select_consumer_lane()`
- `attach_fault_reporter()`
- `on_raw_frame()`
- `try_push()`
- `push()`
- `try_pop()`
- `constexpr()`
- `pop()`
- `occupancy()`
- `approx_size()`
- `pop_batch()`
- `push_batch()`
- `invalidate_by_ptr()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
