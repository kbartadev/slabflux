# Foundation: MPMC Conduit ([`slabflux/core/mpmc_conduit.hpp`](../../../include/slabflux/core/mpmc_conduit.hpp))

## 1. Theoretical & Hardware Foundation
- **Sequence-Validated Bounded Ring Buffer**: Each slot in a lane carries an independent atomic sequence ticket (`sequences_[i]`, initialized to `i`) decoupled from the payload array (`data_[i]`). Producers claim `physical_ingress_gate_` via CAS when `slot_ticket == pos` and publish by storing `pos + 1` with `memory_order_release`; consumers claim `physical_egress_gate_` when `slot_ticket == pos + 1` and release the slot by storing `pos + LaneMask + 1` (or `pos + j + k + LaneCapacity` in batch mode). This provides ABA-safe concurrent access without mutexes.
- **Cache-Line Isolation & Contention Sharding**: The conduit shards capacity across `NumLanes` (power-of-two) independent `alignas(64) mpmc_lane` instances, each with `alignas(64)`-separated `physical_ingress_gate_` and `physical_egress_gate_` counters to prevent false sharing. Threads use sticky `thread_local` core-index routing (`cached_core_idx`) to start on a lane derived from their CPU ID and spill over across lanes on saturation or emptiness.
- **HugePage Residency & SIMD Batching**: Each lane allocates its `sequences_` and `data_` arrays in a contiguous `mmap` region (`MAP_HUGETLB | MAP_HUGE_2MB | MAP_POPULATE | MAP_LOCKED` with fallbacks, `madvise` `MADV_HUGEPAGE | MADV_DONTDUMP`, and `mlock` on POSIX; `VirtualAlloc` on Windows). Batch operations (`push_batch`, `pop_batch`) amortize CAS overhead, prefetch cache lines (`_mm_prefetch(..., _MM_HINT_T0)`), and use AVX-512 (`_mm512_loadu_si512` / `_mm512_storeu_si512`) for 8-byte trivially copyable payloads.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/mpmc_conduit.hpp`](../../../include/slabflux/core/mpmc_conduit.hpp) (depends on `hot_path_alignment.hpp`, `os.hpp`, `managed_data.hpp`, `scoped_ptr.hpp`, `hardware_topology.hpp`).
- **Verified Symbols & Invariants**:
  - `template <POD T, std::size_t RequestedSize, std::size_t NumLanes = 8> class alignas(64) mpmc_conduit` in `namespace slabflux::core` (`static_assert` power-of-two `NumLanes`; `TotalSize = max(std::bit_ceil(RequestedSize), NumLanes)`).
  - `select_producer_lane(std::size_t offset)` / `select_consumer_lane(std::size_t offset)`: Caches `hardware_topology::get_current_cpu()` in `thread_local cached_core_idx`.
  - **Ingress / Egress**: `try_push`, `push` (including pointer and `managed_data` overloads), `try_pop`, `pop` (value, reference, and `managed_data` overloads), `push_batch`, `pop_batch`.
  - **Telemetry & Hooks**: `occupancy()`, `approx_size()`, `bind_aphasic_horizon`, `on_conduit_full_drop`, `on_raw_frame`.
  - **Vectorized Invalidation**: `invalidate_by_ptr(T target)` uses `std::bit_cast<int64_t>(target)` with AVX-512 (`_mm512_cmpeq_epi64_mask`, `_mm512_mask_storeu_epi64`), AVX2 (`_mm256_cmpeq_epi64`, `_mm256_blendv_epi8`), and scalar fallback.

## 3. References
1. **Michael, M. M., & Scott, M. L.** (1996). *Simple, Fast, and Practical Non-Blocking and Blocking Concurrent Queue Algorithms*. Proceedings of the 15th Annual ACM Symposium on Principles of Distributed Computing (PODC).
2. **Vyukov, D.** (2014). *Bounded MPMC queue*. 1024cores.net. (Foundational basis for sequence-ticket lock-free ring buffers).
3. **Intel Corporation**. *Intel SDM Vol 3A*. (Instruction references for `LOCK CMPXCHG` and `PAUSE` semantics).
4. **Fowler, M.** (2011). *The LMAX Architecture*. (Mechanical sympathy and ring buffer paradigms).
