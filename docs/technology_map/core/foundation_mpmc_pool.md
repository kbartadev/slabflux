# Foundation: mpmc_pool.hpp

**Header:** [`include/slabflux/core/mpmc_pool.hpp`](../../../include/slabflux/core/mpmc_pool.hpp)

## 1. Theoretical & Hardware Foundation

Lock-free freelist memory pools using single-word Compare-And-Swap (CAS) on a shared head pointer are vulnerable to the ABA problem: if a node is popped, recycled, and pushed back between a thread's read of `head` and its CAS, the CAS succeeds even though the freelist linkage has changed.

`mpmc_pool` solves this while minimizing cross-core cache-line contention:

1. **64-Bit Tagged Epoch Heads (`epoch_nexus`):** Each shard head packs a 32-bit node index and a 32-bit monotonic epoch counter into a single `std::atomic<uint64_t>`. Every push or pop increments the epoch, preventing ABA corruption on 64-bit CAS.
2. **Sharded Intrusive Freelists:** Capacity is partitioned across `NumLanes` (power-of-two, default `8`) `shard` heads, each `alignas(64)` to eliminate false sharing. Threads select a home shard via sticky `cached_core_idx` (`hardware_topology::get_current_cpu()`) and probe neighboring shards on `make_raw` / `make_batch` if a shard is exhausted.
3. **2 MiB HugePage Residency & Batch Amortization:** On POSIX systems, the backing slab (`payload_node` array plus `next_indices_` atomic index array) is rounded to a 2 MiB boundary and allocated with `::mmap` attempting `MAP_HUGETLB | MAP_HUGE_2MB` with `MAP_POPULATE | MAP_LOCKED` (falling back to standard pages if needed), `::madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)`, and `::mlock`. `make_batch` and `release_batch` traverse/link multiple nodes and update the shard head with a single CAS.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/mpmc_pool.hpp`](../../../include/slabflux/core/mpmc_pool.hpp)
- **Namespace:** `slabflux::core`
- **Verified Symbols & Invariants:**
  - `template <typename T> concept SlabElementMPMC` — Requires `std::is_destructible_v<T>` and `sizeof(T) > 0`.
  - `template <SlabElementMPMC T, std::size_t Capacity, std::size_t NumLanes = 8> class alignas(64) mpmc_pool` — Enforces `(NumLanes & (NumLanes - 1)) == 0`.
  - `struct epoch_nexus` — `pack(uint32_t index, uint32_t epoch)`, `unpack_index(uint64_t)`, `unpack_epoch(uint64_t)`.
  - `struct alignas(64) payload_node` and `struct shard` (`alignas(64) std::atomic<uint64_t> head`) — Cache-line-aligned storage and shard heads; `0xFFFFFFFF` marks freelist end.
  - `make_raw(Args&&...)`, `make(Args&&...)`, `make_batch(T** out_ptrs, size_t count)` — O(1) placement-new allocation and batched acquisition with `_mm_prefetch(..., _MM_HINT_T0)` and `_mm_pause()` backoff.
  - `release(T*)`, `release(managed_data<T, mpmc_pool>&)`, `release(scoped_ptr<value_type_pod>&)`, `release_batch(T**, size_t)`, `static_deleter`, `deleter_fn` — Destructor invocation and tagged-head reclamation.
  - `get_index(const T*)`, `get_by_index(uint32_t)`, `get_raw_ptr_by_id(uint32_t)`, `get_raw_ptr()`, `get_raw_ptr_size()`, `capacity()`.

## 3. References

1. Vyukov, Dmitry. "Bounded MPMC queue", 1024cores, 2010.
2. Herlihy, Maurice, and Shavit, Nir. *The Art of Multiprocessor Programming*. Morgan Kaufmann, 2008.
