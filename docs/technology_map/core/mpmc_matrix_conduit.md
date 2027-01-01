# SlabFlux Core: MPMC Matrix Conduit ([`slabflux/core/mpmc_matrix_conduit.hpp`](../../../include/slabflux/core/mpmc_matrix_conduit.hpp))

## 1. Architectural Overview
- **Namespace:** `slabflux::core`
- **Overview & Motivation:** Standard single-ring MPMC queues force all producer and consumer threads onto shared `head`/`tail` atomic counters, causing cache-line ping-ponging (RFO stalls) across CPU cores, while standard heap-backed queues incur page-fault jitter, TLB misses, unpredictable allocation latency, and underutilized SIMD memory bandwidth from scalar element-by-element copies. `mpmc_matrix_conduit` addresses this by providing a statically-sharded, lock-free Multi-Producer Multi-Consumer conduit in `slabflux::core` for shared-memory (SHM) and IPC paths where producer/consumer lane mappings (`lane_id`) are known or hashed deterministically at compile time. Topology-aware routing traits in `slabflux/core/topology_traits.hpp` use it to distribute traffic across `NumLanes` hugepage-backed, `mlock`-pinned lanes with AVX-512 8-element batch draining whenever explicit lane-addressed MPMC routing is needed without dynamic lane-selection overhead.
- **Execution & Memory Model:**
  - **Decoupled Array Architecture:** Separates monotonic `std::atomic<std::size_t>` sequence metadata from `T` payload slots into parallel cache-line-aligned regions per lane.
  - **Hardware-Managed Residency:** On POSIX (`!_WIN32`), each lane allocates memory via `::mmap` attempting `MAP_HUGETLB | MAP_HUGE_2MB | MAP_LOCKED | MAP_POPULATE`, falling back to `MAP_POPULATE | MAP_LOCKED`, and finally `MAP_PRIVATE | MAP_ANONYMOUS`, followed by `::madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)` and `::mlock(...)`. On Windows (`_WIN32`), uses `::VirtualAlloc(..., MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)`. Throws `std::bad_alloc` on allocation failure.
  - **AVX-512 Batching:** Drains 8-byte trivially copyable payloads in 8-element (`512`-bit) bursts using `_mm512_loadu_si512` / `_mm512_storeu_si512` when aligned within a contiguous non-wrapping lane slice.

## 2. Data Structures, Memory Layout & Alignment
- **Template Parameters:** `template <POD T, std::size_t RequestedSize, std::size_t NumLanes = 8>`
  - **Compile-Time Constraints & Constants:**
    - `static_assert((NumLanes & (NumLanes - 1)) == 0, "NumLanes must be power-of-two");`
    - `MinTotal = NumLanes * 2`
    - `TotalSize = (RequestedSize < MinTotal) ? MinTotal : std::bit_ceil(RequestedSize)`
    - `LaneCapacity = TotalSize / NumLanes`
    - `LaneMask = LaneCapacity - 1`
    - `LanesMask = NumLanes - 1`
- **Type Aliases:**
  - `using value_type = T`
  - `using value_type_pod = std::remove_pointer_t<T>`
- **`struct alignas(64) mpmc_lane`** (private nested type):
  - `alignas(64) std::atomic<std::size_t>* sequences_{nullptr}`
  - `T* data_{nullptr}`
  - `std::size_t total_bytes_{0}`
  - `alignas(64) std::atomic<std::size_t> physical_ingress_gate_{0}`
  - `alignas(64) std::atomic<std::size_t> physical_egress_gate_{0}`
- **Storage:** `std::array<mpmc_lane, NumLanes> lanes_` inside `class alignas(64) mpmc_matrix_conduit` (non-copyable).

## 3. Algorithms, Concurrency & Invariants
- **Sequence Initialization:** Each lane initializes `sequences_[i]` to `i` for `i in [0, LaneCapacity)`.
- **Producer Push (`try_push_lane`):**
  1. Indexes `lanes_[lane_id & LanesMask]`.
  2. Loads `pos = lane.physical_ingress_gate_.load(std::memory_order_relaxed)` and `seq = lane.sequences_[pos & LaneMask].load(std::memory_order_acquire)`.
  3. Checks `dif = (intptr_t)seq - (intptr_t)pos`. When `dif == 0` (`__builtin_expect(..., 1)`), claims the slot via `lane.physical_ingress_gate_.compare_exchange_strong(pos, pos + 1, std::memory_order_relaxed)`.
  4. Writes `lane.data_[pos & LaneMask] = item` and publishes `lane.sequences_[pos & LaneMask].store(pos + 1, std::memory_order_release)`.
  5. Returns `false` if the slot is not free or CAS fails.
- **Consumer Batch Pop (`pop_batch_lane`):**
  1. Loads `pos = lane.physical_egress_gate_.load(std::memory_order_relaxed)` and `seq = lane.sequences_[pos & LaneMask].load(std::memory_order_acquire)`.
  2. Checks `dif = (intptr_t)seq - (intptr_t)(pos + 1)`. If `dif != 0`, returns `0`.
  3. Computes `avail = lane.physical_ingress_gate_.load(std::memory_order_relaxed) - pos` (clamped to `1` if `0`), `count = std::min(avail, max_count)`, and claims the batch via `lane.physical_egress_gate_.compare_exchange_strong(pos, pos + count, std::memory_order_relaxed)`. Returns `0` on CAS failure.
  4. Processes `count` items in chunks of up to `8` (`sub`):
     - **Vyukov Invariant Spin:** For each `curr_pos = pos + j + k`, spins with `while (lane.sequences_[curr_pos & LaneMask].load(std::memory_order_acquire) != curr_pos + 1)` (issuing `_mm_pause()` on x86-64) until the producer finishes publishing.
     - **Payload Transfer:** If `std::is_trivially_copyable_v<T> && sizeof(T) == 8`, `sub == 8`, and `((pos + j) & LaneMask) + 8 <= LaneCapacity`, copies 8 elements via `_mm512_storeu_si512` / `_mm512_loadu_si512`; otherwise falls back to element-wise `std::move`.
     - **Slot Release:** Stores `pos + j + k + LaneMask + 1` into `lane.sequences_[(pos + j + k) & LaneMask]` with `std::memory_order_release`.

## 4. Public API & Signatures
- `template <POD T, std::size_t RequestedSize, std::size_t NumLanes = 8> class alignas(64) mpmc_matrix_conduit`:
  - `using value_type = T`
  - `using value_type_pod = std::remove_pointer_t<T>`
  - `mpmc_matrix_conduit()` — Allocates and locks per-lane sequence and data arrays; throws `std::bad_alloc` on failure.
  - `~mpmc_matrix_conduit()` — Unlocks and unmaps (`munlock`/`munmap` on POSIX, `VirtualFree` on Windows) each lane's memory.
  - `mpmc_matrix_conduit(const mpmc_matrix_conduit&) = delete`
  - `mpmc_matrix_conduit& operator=(const mpmc_matrix_conduit&) = delete`
  - `SLAB_FORCE_INLINE bool try_push_lane(std::size_t lane_id, const T& item) noexcept`
  - `SLAB_FORCE_INLINE std::size_t pop_batch_lane(std::size_t lane_id, T* out_batch, std::size_t max_count) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
