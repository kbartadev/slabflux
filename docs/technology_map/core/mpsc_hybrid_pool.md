# SlabFlux Core: MPSC Hybrid Pool ([`slabflux/core/mpsc_hybrid_pool.hpp`](../../../include/slabflux/core/mpsc_hybrid_pool.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

Standard general-purpose allocators incur OS page-fault latency, swap risk, TLB misses on large state blocks, and cross-core cache invalidations (RFO stalls) when worker threads return objects directly to a producer's active allocation path. In cross-process shared-memory (SHM) and high-frequency MPSC workloads, freeing memory into the producer's active stack pollutes its L1-D cache.

`mpsc_hybrid_pool` and `os_memory_provider` in `slabflux::core` solve this with a hybrid Multi-Producer Single-Consumer memory pool that combines explicit OS physical residency control (2MB HugePages via `mmap`/`MAP_POPULATE`/`MAP_LOCKED`) with an asymmetric lock-free return ring and epoch-packed ABA-hardened pointers. Designed for cross-process (SHM) and cross-core high-frequency resource management, it enables one allocator thread to dispense `O(1)` slots while multiple consumer or worker threads return them asynchronously without stalling the allocator's L1 cache; `spsc_ring_pool` also reuses `os_memory_provider` from this header.

Concept enforcement to match the MC/SC standards. Physical Allocation. C Pool.

* High-Performance Design: 1. Asymmetric Egress: Uses a lock-free return ring to allow cross-thread reclamation without polluting the producer's L1-D cache or causing RFO stalls. 2. Distributed Metadata: Shards state between atomic markers and intrusive next-links to maximize parallel instruction throughput. 3. Physical Residency: Forces the OS to map memory to physical RAM immediately (MAP_POPULATE) and prevents swapping (MAP_LOCKED). 4. TLB Optimization: Defaults to 2MB HugePages to minimize TLB misses during large state-block traversals. * API Contract: 1. ALLOCATION: Deterministic O(1). Supports shared (atomic) and local modes. 2. RECLAMATION: Asymmetric. Supports automatic or manual ring reclamation. Proprietary pointer packing/unpacking logic for ABA hardening. This ensures bit-perfect, O(1) epoch management.

## 2. Declared Symbols & API
- `concept SlabElementHybrid`
- `class os_memory_provider`
- `class mpsc_hybrid_pool`
- `struct node`
- `struct epoch_nexus`
- `using value_type`
- `using value_type_pod`
- `allocate()`
- `pack()`
- `unpack_index()`
- `unpack_epoch()`
- `mpsc_hybrid_pool()`
- `make_raw()`
- `constexpr()`
- `make_batch()`
- `get_index()`
- `get_by_index()`
- `make()`
- `get_raw_ptr_by_id()`
- `get_raw_ptr()`
- `capacity()`
- `release_batch()`
- `release()`
- `deleter_fn()`
- `reclaim_returns()`

## 3. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
