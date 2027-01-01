# Diffusion Matrix Conduit ([`diffusion_matrix_conduit.hpp`](../../../include/slabflux/core/diffusion_matrix_conduit.hpp))

## 1. Architectural Overview
Dynamically routed multi-lane queues still incur lane-selection overhead or centralized ticket contention, and standard heap allocations (`new`/`malloc`) can suffer page-fault jitter without huge-page backing or physical memory locking (`mlock`). `slabflux::core::diffusion_matrix_conduit` addresses both issues as a statically lane-indexed (`try_push_lane`, `pop_batch_lane`), hugepage/mlock-backed multi-lane lock-free conduit swept using AVX2 SIMD instructions. Unlike dynamically routed variants, producers and consumers target specific `lane_id` indices, enabling deterministic, hardcoded cross-core topologies.

Each lane replaces traditional 8-byte sequence tickets per slot with a contiguous 1-byte state matrix (`std::atomic<uint8_t>`). This compressed state array fits directly into 256-bit YMM registers, allowing 32 slots to be scanned in a single SIMD radar sweep while maintaining macro-FIFO progression and supporting Head-of-Line (HoL) bypass.

## 2. Data Structures, Memory Layout & Alignment
`diffusion_matrix_conduit<T, RequestedSize, NumLanes = 8>` is constrained by `core::POD T` and aligned to 64 bytes (`alignas(64)`):

- **Compile-Time Constants & Constraints**:
  - `static_assert((NumLanes & (NumLanes - 1)) == 0, "NumLanes must be power-of-two")`: `NumLanes` (default `8`) must be a power of two.
  - `MinTotal = NumLanes * 32`: Minimum capacity of 32 slots per lane for AVX2 sweeps.
  - `TotalSize = (RequestedSize < MinTotal) ? MinTotal : std::bit_ceil(RequestedSize)`
  - `LaneCapacity = TotalSize / NumLanes`
  - `static_assert((LaneCapacity % 32) == 0, "Lane capacity must be a multiple of 32 for AVX2 alignment.")`
  - `LaneMask = LaneCapacity - 1` and `LanesMask = NumLanes - 1` for bitmask indexing.
- **Slot State Encoding (`uint8_t`)**:
  - `STATE_EMPTY = 0`
  - `STATE_RESERVED = 1`
  - `STATE_READY = 2`
  - `STATE_CLAIMED = 3`
- **`struct alignas(64) matrix_lane`**:
  - `alignas(64) std::atomic<uint8_t>* states_{nullptr}`: Pointer to the 1-byte state array for the lane.
  - `T* data_{nullptr}`: Pointer to the payload array for the lane, located immediately after the 64-byte-aligned state array in the same allocation.
  - `std::size_t total_bytes_{0}`: Total byte size of the lane's memory region (`state_bytes + data_bytes`, each rounded up to a 64-byte boundary).
  - `alignas(64) std::atomic<size_t> ingress_cursor_{0}`: Lazy hint cursor for producer wavefronts, isolated on its own cache line.
  - `alignas(64) std::atomic<size_t> egress_cursor_{0}`: Lazy hint cursor for consumer wavefronts, isolated on its own cache line.
- **Storage**: `std::array<matrix_lane, NumLanes> lanes_`.

### Memory Allocation Strategy
On construction, each lane allocates `total_bytes_`:
- **POSIX (`!_WIN32`)**: Attempts `::mmap` with `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_LOCKED | MAP_HUGETLB | MAP_HUGE_2MB`. If that fails, falls back to `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_LOCKED`, and then to `MAP_PRIVATE | MAP_ANONYMOUS` (throwing `std::bad_alloc` on `MAP_FAILED`). Applies `::madvise(..., MADV_HUGEPAGE | MADV_DONTDUMP)` and `::mlock(...)`.
- **Windows (`_WIN32`)**: Uses `::VirtualAlloc(..., MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)`, throwing `std::bad_alloc` on failure.
- All `LaneCapacity` atomic state entries are placement-new initialized to `STATE_EMPTY`.

## 3. Algorithms, Concurrency & Invariants
- **AVX2 Radar Sweep (`try_push_lane`)**:
  1. Loads `ingress_cursor_` with `std::memory_order_relaxed` as `start_idx`.
  2. Iterates across `LaneCapacity` in 32-slot sectors (`offset += 32`). Computes `logical_base = (start_idx + offset) & ~31ULL` and `physical_base = logical_base & LaneMask`.
  3. Loads 32 state bytes via `_mm256_load_si256` and compares against `v_empty` (`_mm256_setzero_si256()`) using `_mm256_cmpeq_epi8` and `_mm256_movemask_epi8`.
  4. On the first sector (`offset == 0`), masks out bits behind `current_logical & 31` (`mask &= ~((1ULL << bit_offset) - 1)`).
  5. Scans set bits using `__builtin_ctz` (`_BitScanForward` on MSVC). Attempts `compare_exchange_strong(STATE_EMPTY, STATE_RESERVED, std::memory_order_acquire)`. On success, writes `item` to `data_[physical_target]`, publishes `STATE_READY` with `std::memory_order_release`, and advances `ingress_cursor_` to `logical_target + 1`. On CAS contention, clears the lowest set bit (`mask &= (mask - 1)`) and checks the next slot.
- **Vector Batch Pop (`pop_batch_lane`)**:
  1. Loads `egress_cursor_` with `std::memory_order_relaxed` and sweeps 32-slot sectors comparing against `v_ready` (`_mm256_set1_epi8(STATE_READY)`).
  2. If `mask == 0` for a sector, breaks immediately (sector is dry).
  3. For each ready bit while `popped < max_count`, attempts `compare_exchange_strong(STATE_READY, STATE_CLAIMED, std::memory_order_acquire)`.
  4. Extracts the payload into `out_batch[popped]` via direct assignment (pointers), `std::move` (move-assignable types), or `std::memcpy` (non-move-assignable PODs).
  5. Stores `STATE_EMPTY` with `std::memory_order_release` and advances `egress_cursor_` to `logical_target + 1`.
- **Monotonic Cursor Advancement (`advance_cursor`)**: Uses a `compare_exchange_weak` loop with `std::memory_order_relaxed` while `static_cast<intptr_t>(new_val - current) > 0`, ensuring lazy hint cursors only move forward.

## 4. Public API & Signatures
- `using value_type = T;`
- `using value_type_pod = std::remove_pointer_t<T>;`
- `diffusion_matrix_conduit()` / `~diffusion_matrix_conduit()`
- `diffusion_matrix_conduit(const diffusion_matrix_conduit&) = delete;`
- `diffusion_matrix_conduit& operator=(const diffusion_matrix_conduit&) = delete;`
- `SLAB_FORCE_INLINE bool try_push_lane(std::size_t lane_id, const T& item) noexcept` — Non-blocking push to `lane_id & LanesMask`; returns `false` if all slots in the lane are occupied.
- `SLAB_FORCE_INLINE std::size_t pop_batch_lane(std::size_t lane_id, T* out_batch, std::size_t max_count) noexcept` — Pops up to `max_count` items from `lane_id & LanesMask` into `out_batch`; returns the number of popped items.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
