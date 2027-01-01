# SlabFlux Bridge: Bridge Sync ([`bridge_sync.hpp`](../../../include/slabflux/bridge/bridge_sync.hpp))

## 1. Architectural Overview
In the SlabFlux bimodal architecture, crossing the boundary from the high-velocity, deterministic hot-path (Trading/AI) into non-deterministic background domains (Logging, Telemetry, Auditing) is inherently dangerous. Passing state or telemetry using `std::mutex`, condition variables, or `std::shared_ptr` reference counting introduces lock contention, priority inversion, heap allocation, and cache-line bouncing (false sharing), while deep-copying wide state slabs on every handoff wastes CPU cycles on the hot path.

`bridge_sync.hpp` (`slabflux::bridge`) provides lock-free, NUMA-local cross-domain synchronization primitives—`bridge_base`, `spsc_data_bridge`, `mpmc_data_bridge`, `spsc_event_bridge`, and `mpmc_event_bridge`—backed by a 64-byte-aligned `wide_state_slab` seqlock and `core::conduit` queues. Hot-path publishers update the seqlock or pass pooled pointers in O(1), while cold-path subscribers read consistent wide state via `try_read_wide()` (using `_mm_lfence()` and AVX-512 loads) or consume events via RAII proxies that return memory to the origin pool on scope exit, moving ownership across thread contexts without invoking POSIX locks or stalling hot-path execution cores.

## 2. O(1) Boundary Handoff
Standard synchronization queues require deep copies or atomic contention to transfer data between threads. 
The `bridge_sync` eliminates this by utilizing physical memory sovereignty:
- Instead of copying payloads, the hot-path passes raw, pinned pointers directly into the synchronization boundary.
- The handoff executes in O(1) time using relaxed atomic sequence markers (Seqlock variants), allowing the primary execution core to instantly abandon the object and return to polling the network.

## 3. RAII Deletion Proxies
A critical challenge in zero-allocation, zero-copy systems is knowing when it is safe to recycle the memory back into the `spsc_pool` after the background thread has finished processing it.

The bridge solves this deterministically:
- It wraps the boundary pointer in a customized `consume()` payload proxy.
- When the cold-path thread (e.g., the telemetry aggregator) finishes reading the telemetry data and the proxy goes out of scope, its RAII destructor automatically invokes the origin pool's `release()` method.
- This guarantees zero memory leaks and mathematically sound cross-thread object lifecycles without distributed garbage collection.

## 4. Hardware SMT Scaling
To maximize bandwidth across NUMA nodes, `bridge_sync` perfectly aligns its internal state markers to 64-byte boundaries, preventing False Sharing between the hot-path publisher and the cold-path subscriber.

## API & Symbols Reference
- `struct wide_state_slab`
- `class bridge_base`
- `class spsc_data_bridge`
- `class mpmc_data_bridge`
- `class spsc_event_bridge`
- `class mpmc_event_bridge`
- `bridge_base()`
- `try_read_wide()`
- `constexpr()`
- `send()`
- `try_send()`
- `consume_one()`
- `spsc_event_bridge()`
- `mpmc_event_bridge()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
- [`slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)
- [`slabflux/core/conduit.hpp`](../../../include/slabflux/core/conduit.hpp)
