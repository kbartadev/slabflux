# Foundation: mpmc_conduit.hpp

**Header:** [`include/slabflux/core/mpmc_conduit.hpp`](../../../include/slabflux/core/mpmc_conduit.hpp)

## 1. Theoretical & Hardware Foundation

Bounded multi-producer, multi-consumer (MPMC) ring buffers face two primary hardware bottlenecks on multi-socket and many-core CPUs: cache-line ping-pong (Read-For-Ownership / MESI invalidations) on shared head/tail cursors, and ABA hazards when slots wrap around concurrently.

`mpmc_conduit` addresses both with three mechanisms:

1. **Sequence-Validated Ring Slots (Vyukov-style):** Each slot carries an atomic sequence ticket (`sequences_[i]`) initialized to its slot index `i`. Producers claim an ingress ticket via CAS on `physical_ingress_gate_` only when `slot_ticket == pos`, publish the payload, and advance the sequence to `pos + 1` with `memory_order_release`. Consumers claim an egress ticket on `physical_egress_gate_` only when `slot_ticket == pos + 1`, read/move the payload, and recycle the slot by storing `pos + LaneMask + 1` (or `pos + j + k + LaneCapacity` in `pop_batch`) with `memory_order_release`.
2. **Contention Sharding & Cache-Line Isolation:** Capacity is partitioned across `NumLanes` (power-of-two, default `8`) independent `alignas(64) mpmc_lane` instances. Within each lane, `sequences_`, `physical_ingress_gate_`, and `physical_egress_gate_` are `alignas(64)` to prevent false sharing. Threads use sticky core-local lane routing (`cached_core_idx` populated once from `hardware_topology::get_current_cpu()`) and spill over across adjacent lanes under contention.
3. **Physical Residency & SIMD Batching:** On POSIX targets, each lane allocates its detached `sequences_` and `data_` arrays via `::mmap` attempting `MAP_HUGETLB | MAP_HUGE_2MB` with `MAP_POPULATE | MAP_LOCKED` (falling back to standard pages if unavailable), followed by `::madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)` and `::mlock`. Batch transfers (`push_batch` / `pop_batch`) amortize CAS overhead across up to `max_count` slots and use `_mm512_loadu_si512` / `_mm512_storeu_si512` for contiguous 8-element runs of 8-byte trivially copyable types, while `invalidate_by_ptr` scans lanes using AVX-512 (`_mm512_cmpeq_epi64_mask`, `_mm512_mask_storeu_epi64`) or AVX2 (`_mm256_cmpeq_epi64`, `_mm256_blendv_epi8`) with scalar fallback.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/mpmc_conduit.hpp`](../../../include/slabflux/core/mpmc_conduit.hpp)
- **Namespace:** `slabflux::core`
- **Verified Symbols & Invariants:**
  - `template <POD T, std::size_t RequestedSize, std::size_t NumLanes = 8> class alignas(64) mpmc_conduit` — Enforces `(NumLanes & (NumLanes - 1)) == 0`; rounds capacity via `std::bit_ceil(RequestedSize)` (clamped to `>= 2` and `>= NumLanes`) and divides into `LaneCapacity = TotalSize / NumLanes`.
  - `struct alignas(64) mpmc_lane` — Holds `alignas(64) std::atomic<std::size_t>* sequences_`, `T* data_`, `total_bytes_`, `alignas(64) std::atomic<std::size_t> physical_ingress_gate_`, and `alignas(64) std::atomic<std::size_t> physical_egress_gate_`.
  - `select_producer_lane(std::size_t)` / `select_consumer_lane(std::size_t)` — Sticky thread-local `cached_core_idx` routing via `hardware_topology::get_current_cpu()`.
  - `try_push`, `push`, `try_pop`, `pop`, `push_batch`, `pop_batch` — Single-item and CAS-N batch operations with `_mm_pause()` exponential backoff (`1U << (retries & 3)`), `_mm_prefetch(..., _MM_HINT_T0)` cache-line warming, and `managed_data<value_type_pod, Pool>` overloads.
  - `invalidate_by_ptr(T target)` — SIMD-accelerated scan using `std::bit_cast<int64_t>(target)`.
  - `occupancy()`, `approx_size()`, `on_raw_frame(...)`, `bind_aphasic_horizon(...)`, `on_conduit_full_drop()`.

## 3. References

1. Vyukov, Dmitry. "Bounded MPMC queue", 1024cores, 2010.
2. Intel Corporation. *Intel® 64 and IA-32 Architectures Software Developer's Manual* (Atomic Operations).
