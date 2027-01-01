# SlabFlux Core: Pinned Allocator SPSC ([`pinned_allocator_spsc.hpp`](../../../include/slabflux/core/pinned_allocator_spsc.hpp))

## 1. Architectural Overview
Even lock-free MPMC allocators pay atomic Compare-And-Swap (CAS) and ABA-tagging overhead on every allocation and free, which is unnecessary in strict 1:1 producer-consumer pipelines, while standard heap allocators incur syscall, lock, and page-fault jitter.

`pinned_allocator_spsc<T, Capacity>` is an ultra-fast, NUMA-pinned, hugepage-backed (with locked-page fallback) Single-Producer Single-Consumer slab allocator designed for zero-allocation object recycling across isolated pipelines. Using a shadow-pointer and detached free-ring pattern with cache-line-isolated producer and consumer state, it serves as the primary object pool for `rte::environment`, `baremetal_egress`, `causal_mesh`, `fused_nexus_node`, and `io_uring`/DPDK/XDP/SHM transport stages for zero-CAS frame and event recycling.

## 2. Dedicated Node Pinning
Uses OS-level strict bindings (`mbind`) to lock the allocator physically onto the same silicon die as the threads communicating over it, avoiding QPI/Infinity Fabric traversal latencies.

## 3. Wait-Free Reacquisition
Because it is locked to an SPSC paradigm, it avoids atomic CAS (Compare-And-Swap) loops entirely. Object allocation and deallocation execute linearly in under 5 CPU cycles, yielding the ultimate low-latency memory dispenser.

## API & Symbols Reference
- `using value_type`
- `make_raw()`
- `make_batch()`
- `release_batch_no_publish()`
- `publish_free_tail()`
- `release_batch()`
- `free()`
- `get_index()`
- `release()`
- `is_empty()`
- `data()`
- `get_ptr()`
- `size_bytes()`
- `capacity()`
- `get_raw_ptr()`
- `get_raw_ptr_size()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
