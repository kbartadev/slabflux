# SlabFlux Core: Slab Allocator ([`slab_allocator.hpp`](../../../include/slabflux/core/slab_allocator.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** General-purpose `malloc`/`free` allocators suffer from heap fragmentation, unpredictable latency from OS page faults or kernel locks, and ABA corruption or MESI cache-line thrashing when accessed concurrently across threads or shared-memory (SHM) processes.
- **What It Is For & Where It Fits:** `slabflux::core::slab_allocator<T, Capacity>` is a fixed-capacity, wait-free, cache-line-aligned (`alignas(64)`) memory pool in `slabflux::core` designed for high-frequency homogeneous objects and SHM/IPC dataflows. It partitions metadata (`next_free_index`) from `T` storage inside 64-byte-aligned `cell` entries (`slab_chunk_layout`), uses a 64-bit tagged `free_head_` to prevent ABA issues, supports `mlock`/`MAP_LOCKED` residency, and integrates with `managed_data<T>` and `scoped_ptr`. Engineers use it whenever deterministic O(1) object recycling without OS heap overhead is required.

## 1. Architectural Overview
While `pinned_allocator` focuses on NUMA-aware physical RAM pinning, the `slab_allocator` provides a traditional, highly predictable contiguous block manager. It is designed to service zero-allocation frameworks by recycling memory slots for homogeneous structures (like order objects or network frame wrappers) without ever yielding to the OS.

## 2. Deterministic Fragmentation Control
Standard `malloc` implementations fragment memory when objects of various sizes are allocated and freed randomly. 
The `slab_allocator` strictly allocates typed arrays (`T[N]`) upfront.
- **Object Recycling**: When an object is "freed," it is not returned to the kernel. Instead, its pointer is pushed onto an internal, cache-aligned LIFO free-list.
- **Spatial Predictability**: Because all objects of type `T` reside in the exact same contiguous virtual memory region, the CPU's hardware prefetcher can effortlessly predict access patterns during iterative sweeps, minimizing L1 Data Cache misses.

## 3. Wait-Free Ingress/Egress
The free-list operates entirely without mutexes or blocking synchronization:
- By using bounded array indices instead of dynamic node allocations for the free-list itself, pushing and popping available slots compiles down to a few arithmetic instructions.
- For single-threaded data planes (`spsc` deployments), the allocator skips atomic Compare-And-Swap (CAS) instructions entirely, resolving allocations in under 5 CPU cycles.

## 4. Lifecycle Integration
The `slab_allocator` pairs seamlessly with `managed_data<T>`. When the RAII wrapper expires, it invokes the allocator's `release(ptr)` method directly, guaranteeing leak-free operation in ultra-high-frequency environments where millions of objects are instantiated and destroyed per second.

## API & Symbols Reference
- `struct slab_chunk_layout`
- `struct cell`
- `using value_type`
- `make_raw()`
- `get_index()`
- `get_by_index()`
- `construct()`
- `deleter_fn()`

## Internal Dependencies
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
