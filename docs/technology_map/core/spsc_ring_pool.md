# SlabFlux Core: SPSC Ring Pool ([`slabflux/core/spsc_ring_pool.hpp`](../../../include/slabflux/core/spsc_ring_pool.hpp))

## 1. Architectural Overview
General-purpose allocators (`malloc`/`new`) and multi-producer memory pools rely on global locks, thread-local caches with cross-thread free-list contention, or atomic CAS loops when objects are allocated on one core and freed on another, causing unbounded latency spikes.

`slabflux::core::spsc_ring_pool` (exposed via `pool.hpp`) is a wait-free, O(1) fixed-capacity memory pool backed by an `spsc_ring_conduit` of free pointers that enforces SPSC standards and returns RAII `managed_data` handles, collapsing ownership and returning memory to the free-ring. Designed for strictly isolated 1:1 producer-consumer pipelines—such as Core A allocating buffers for `io_uring` or `AF_XDP` ingestion and Core B releasing them—it leverages the SPSC ring's shadow pointers to transfer ownership across cores without atomic bus locking or cross-core contention. Both allocation and release are wait-free O(1) operations under a strict contract: the topology must be 1:1 (multiple allocators or releasers will cause corruption), and allocation is non-blocking, returning `nullptr` if the free-ring is empty.

## 2. Declared Symbols & API
- `concept SlabElementSPSC`
- `class spsc_ring_pool`
- `struct storage_node`
- `using value_type`
- `using value_type_pod`
- `spsc_ring_pool()`
- `release_to_ring()`
- `deleter_fn()`
- `release()`
- `constexpr()`
- `release_batch()`
- `make_batch()`
- `make_raw()`
- `make()`
- `get_raw_ptr_by_id()`
- `get_raw_ptr()`
- `get_raw_ptr_size()`
- `capacity()`

## 3. Internal Dependencies
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- [`slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)
- [`slabflux/core/mpsc_hybrid_pool.hpp`](../../../include/slabflux/core/mpsc_hybrid_pool.hpp)
