# Blueprint: Diffusion Conduits

## 1. Architectural Role
The diffusion conduit family provides lock-free, hugepage-backed ring/matrix channels that replace centralized `head`/`tail` ticket counters with 1-byte per-slot atomic state arrays swept via AVX2 SIMD instructions. By scattering or advancing threads across cache-line-aligned state vectors, these conduits eliminate MESI Read-For-Ownership (RFO) cache-line bouncing across SPSC, MPMC, and statically-routed multi-lane topologies.

## 2. Core Components & API Quick-Reference
All classes reside in `namespace slabflux::core` and are `alignas(64)` and non-copyable:

- **`spatial_diffusion_conduit<T, RequestedSize>`** ([`spatial_diffusion_conduit.hpp`](../../../include/slabflux/core/spatial_diffusion_conduit.hpp)) — Unordered, headless MPMC matrix.
  - `Capacity`: `(RequestedSize < 32) ? 32 : std::bit_ceil(RequestedSize)` (multiple of 32).
  - State tokens: `STATE_EMPTY (0)`, `STATE_RESERVED (1)`, `STATE_READY (2)`, `STATE_CLAIMED (3)`.
  - Threads start at a thread-local 32-aligned sector (`get_diffused_cursor()`) and scan 32 slots per cycle via `_mm256_loadu_si256` / `_mm256_movemask_epi8`.
  - Methods: `try_push(const T&)`, `try_push(T*)`, `push(const T&)`, `try_pop(T&)`, `pop()`, `occupancy()`, `approx_size()`, plus `managed_data` overloads.
- **`ordered_diffusion_conduit<T, RequestedSize>`** ([`ordered_diffusion_conduit.hpp`](../../../include/slabflux/core/ordered_diffusion_conduit.hpp)) — Ordered MPMC matrix with monotonic hint cursors (`ingress_cursor_`, `egress_cursor_`).
  - Clips bitmasks behind the active wavefront to preserve FIFO progression while allowing head-of-line bypass across stalled slots.
  - Methods: `try_push(const T&)`, `try_push(T*)`, `push(const T&)`, `try_pop(T&)`, `pop()`, `occupancy()`, `approx_size()`, plus `managed_data` overloads.
- **`diffusion_matrix_conduit<POD T, RequestedSize, NumLanes = 8>`** ([`diffusion_matrix_conduit.hpp`](../../../include/slabflux/core/diffusion_matrix_conduit.hpp)) — Statically-indexed multi-lane matrix (`NumLanes` must be a power of two; `LaneCapacity` is a multiple of 32).
  - Each `matrix_lane` owns isolated `states_`, `data_`, `ingress_cursor_`, and `egress_cursor_`.
  - Methods: `try_push_lane(std::size_t lane_id, const T& item)`, `pop_batch_lane(std::size_t lane_id, T* out_batch, std::size_t max_count)`.
- **`spsc_diffusion_conduit<T, RequestedSize>`** ([`spsc_diffusion_conduit.hpp`](../../../include/slabflux/core/spsc_diffusion_conduit.hpp)) — SPSC matrix using non-atomic thread-local `ingress_cursor_` / `egress_cursor_` and 2-state transitions (`STATE_EMPTY = 0`, `STATE_READY = 1`).
  - Scalar methods: `try_push`, `push`, `try_pop`, `pop`, `peek()`, `consume()`, `on_raw_frame(const T&, int)`.
  - Batching & telemetry: `push_batch(const T*, size_t)`, `pop_batch(T*, size_t)` (vectorized AVX2/AVX-512 fast path when `std::is_trivially_copyable_v<T> && sizeof(T) == 8`), `revert_batch(const T*, size_t)`, `occupancy()`, `approx_size()`, `invalidate_by_ptr(T)`, `attach_fault_reporter(void*, void(*)(void*, uint32_t))`, `on_conduit_full_drop()`.

## 3. Integration & Constraints
- **Memory & Alignment**: On Linux, constructors allocate `meta_`/`states_` and `data_` in a single contiguous `mmap` region, attempting `MAP_HUGETLB | MAP_HUGE_2MB` with `MAP_LOCKED | MAP_POPULATE` and falling back to standard `mmap` + `madvise(MADV_HUGEPAGE | MADV_DONTDUMP)` + `mlock`. On Windows, `VirtualAlloc` is used.
- **SIMD & Capacity**: `Capacity` (and `LaneCapacity`) is rounded up via `std::bit_ceil` to at least 32 and must be a multiple of 32 for AVX2 256-bit state sweeps.
- **Headers**:
  - [`include/slabflux/core/spatial_diffusion_conduit.hpp`](../../../include/slabflux/core/spatial_diffusion_conduit.hpp)
  - [`include/slabflux/core/ordered_diffusion_conduit.hpp`](../../../include/slabflux/core/ordered_diffusion_conduit.hpp)
  - [`include/slabflux/core/diffusion_matrix_conduit.hpp`](../../../include/slabflux/core/diffusion_matrix_conduit.hpp)
  - [`include/slabflux/core/spsc_diffusion_conduit.hpp`](../../../include/slabflux/core/spsc_diffusion_conduit.hpp)
- **Sibling Docs**: [diffusion_conduits.md](diffusion_conduits.md), [diffusion_matrix_conduit.md](diffusion_matrix_conduit.md), [ordered_diffusion_conduit.md](ordered_diffusion_conduit.md)
