# Foundation: mpmc_sharded_conduit.hpp

**Header:** [`include/slabflux/core/mpmc_sharded_conduit.hpp`](../../../include/slabflux/core/mpmc_sharded_conduit.hpp)

## 1. Theoretical & Hardware Foundation

When multiple producer and consumer threads contend on a single bounded ring buffer, the shared ingress and egress cache lines suffer frequent Read-For-Ownership (RFO) stalls across the CPU interconnect. Sharding the ring into independent lanes distributes atomic traffic across cores while preserving bounded memory footprints.

`mpmc_sharded_conduit` implements a sharded Vyukov sequence-validated matrix:

1. **Sharded Lanes & Locality Routing:** Total capacity (`std::bit_ceil(RequestedSize)`, minimum `2`) is divided across `NumLanes` (power-of-two, default `8`) `alignas(64) mpmc_lane` structures. Producers start at their core-local lane via sticky `cached_core_idx` (`hardware_topology::get_current_cpu()`) and probe subsequent lanes if full. Consumers in `try_pop` start from `thread_local last_pop_lane_` (falling back to `cached_core_idx`) to exploit temporal lane locality when draining items.
2. **Decoupled Sequence & Payload Arrays:** Each lane isolates `sequences_` (`std::atomic<std::size_t>*`), `physical_ingress_gate_`, and `physical_egress_gate_` on `alignas(64)` boundaries, separate from the `T* data_` payload buffer. Slot sequences prevent ABA races across wrap-around.
3. **HugePage Residency & SIMD Batch/Invalidation Paths:** On POSIX, each lane allocates its backing region with `::mmap` attempting `MAP_HUGETLB | MAP_HUGE_2MB` with `MAP_POPULATE | MAP_LOCKED` (with fallback to standard pages), `::madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)`, and `::mlock`. `push_batch` and `pop_batch` claim multiple slots in a single CAS and use `_mm512_loadu_si512` / `_mm512_storeu_si512` for contiguous 8-element chunks of 8-byte trivially copyable types; `invalidate_by_ptr` uses AVX-512 (`_mm512_cmpeq_epi64_mask`, `_mm512_mask_storeu_epi64`) or AVX2 (`_mm256_cmpeq_epi64`, `_mm256_blendv_epi8`) with scalar fallback.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/mpmc_sharded_conduit.hpp`](../../../include/slabflux/core/mpmc_sharded_conduit.hpp)
- **Namespace:** `slabflux::core`
- **Verified Symbols & Invariants:**
  - `template <POD T, std::size_t RequestedSize, std::size_t NumLanes = 8> class alignas(64) mpmc_sharded_conduit` — Enforces `(NumLanes & (NumLanes - 1)) == 0`; `LaneCapacity = TotalSize / NumLanes`.
  - `struct alignas(64) mpmc_lane` — Holds `alignas(64)` `sequences_`, `data_`, `total_bytes_`, `physical_ingress_gate_`, and `physical_egress_gate_`.
  - `select_producer_lane(std::size_t)` / `select_consumer_lane(std::size_t)` — Core-local sticky routing; `try_pop` additionally tracks `thread_local std::size_t last_pop_lane_`.
  - `try_push`, `push`, `try_pop`, `pop`, `push_batch`, `pop_batch` — Sequence-validated single and batch operations with `_mm_pause()` backoff, `_mm_prefetch(..., _MM_HINT_T0)`, plus `managed_data` and `scoped_ptr` overloads.
  - `invalidate_by_ptr(T target)` — Vectorized pointer/value zeroing across all lanes using `std::bit_cast<int64_t>(target)`.
  - `occupancy()`, `approx_size()`, `attach_fault_reporter(...)`, `on_raw_frame(...)`.

## 3. References

1. Shavit, Nir, and Zemach, Asaph. "Diffracting Trees", *ACM Transactions on Computer Systems*, 1996.
