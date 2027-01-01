# SlabFlux Core: MPMC Pool ([`mpmc_pool.hpp`](../../../include/slabflux/core/mpmc_pool.hpp))

## 1. Architectural Overview
Standard C++ heap allocators (`malloc`/`new`) introduce unbounded latency spikes, lock contention across threads, and memory fragmentation, and throw `std::bad_alloc` under exhaustion. Naive lock-free free-lists also suffer from the ABA problem and false sharing when concurrent threads allocate and return objects on adjacent metadata.

While `pinned_allocator_spsc` handles single-threaded pipelines, distributed mesh architectures require concurrent object sharing across cores. `mpmc_pool` serves as SlabFlux's thread-safe, bounded, lock-free Multi-Producer Multi-Consumer object pool in `slabflux::core` for managing memory leasing across all CPU cores on a given NUMA node. It dispenses RAII-managed `managed_data<T>` handles (as well as raw and batch pointers) backed by epoch-tagged (`epoch_nexus`) ABA-immune free-lists and cache-line-aligned shards, returning `nullptr` on exhaustion for deterministic load-shedding. It is used across `slabflux::core` pipelines, `event_gateway`, `timing_wheel`, `local_pool`, and conduit tests whenever multiple producers and consumers allocate and reclaim pooled events concurrently.

## 2. Bounded Lock-Free Matrix
Instead of an unbounded heap, the `mpmc_pool` allocates a strict, fixed-size matrix of structures.
- It utilizes an atomic, ABA-immune free-list.
- Memory is retrieved and released using highly optimized `std::atomic::compare_exchange_weak` spin-loops.
- The backing structures are `alignas(64)` padded to prevent threads returning memory from invalidating the cache lines of threads requesting memory (False Sharing).

## 3. RAII Auto-Reclamation
To prevent catastrophic memory leaks in a system lacking garbage collection:
- The pool dispenses `managed_data<T>` smart pointers.
- When a `managed_data` object goes out of scope (e.g., after an event reaches the end of the `pipeline`), its destructor automatically returns the underlying physical pointer to the `mpmc_pool`.

## 4. Memory Exhaustion Agnosia
If the pool is completely exhausted, it does not throw `std::bad_alloc`. Instead, it returns `nullptr`, allowing the caller to gracefully route the failure to the `aphasic_horizon_` for deterministic load-shedding without unwinding the stack.

## API & Symbols Reference
- `concept SlabElementMPMC`
- `struct epoch_nexus`
- `struct payload_node`
- `struct shard`
- `using value_type`
- `using value_type_pod`
- `pack()`
- `unpack_index()`
- `unpack_epoch()`
- `select_lane()`
- `static_deleter()`
- `release_batch()`
- `make_batch()`
- `constexpr()`
- `get_index()`
- `get_by_index()`
- `make_raw()`
- `make()`
- `get_raw_ptr_by_id()`

## Internal Dependencies
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- [`slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)
