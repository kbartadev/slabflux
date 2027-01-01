# SlabFlux Core: Local Pool ([`slabflux/core/local_pool.hpp`](../../../include/slabflux/core/local_pool.hpp))

## 1. Architectural Overview
General-purpose heap allocators (`malloc`/`new`) and lock-free MPMC pools incur atomic RMW (`compare_exchange`, `fetch_add`) instructions, cache-line bouncing, and page-fault latency on every allocation and deallocation. On a single-threaded, thread-confined hot path, any cross-thread synchronization is pure wasted latency.

In `slabflux::core`, `local_pool<T, Capacity>` provides a zero-atomic LIFO object pool optimized for thread-confined buffers and isolated execution units where objects are allocated and freed on the same thread. Backed by 2MB HugePage memory pinned via `mlock` for O(1) physical residency, it eliminates all atomic barriers and CAS loops. It supports single-item (`make`, `make_raw`, `release`) as well as collective batch (`make_batch`, `release_batch`) allocation and reclamation by linking or pulling chains of nodes in a single cycle, and integrates with `managed_data` and `scoped_ptr` via `deleter_fn` for RAII ownership.

## 2. Declared Symbols & API
- `class local_pool`
- `struct payload_node`
- `using value_type`
- `using value_type_pod`
- `local_pool()`
- `static_deleter()`
- `release()`
- `get_index()`
- `get_by_index()`
- `release_batch()`
- `make_batch()`
- `constexpr()`
- `make_raw()`
- `make()`
- `get_raw_ptr_by_id()`
- `deleter_fn()`
- `capacity()`
- `get_raw_ptr()`

## 3. Internal Dependencies
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
