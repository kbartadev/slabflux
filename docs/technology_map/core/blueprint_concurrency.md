# Blueprint: Core Concurrency Architecture

## 1. Architectural Role
The SlabFlux concurrency layer replaces OS mutexes and blocking queues with bounded, lock-free conduits, SIMD-swept diffusion matrices, hardware-clock flow control, LSN reorder buffers, and cache-bypassing non-temporal writers.

## 2. Core Components & API Quick-Reference

- **Sharded Vyukov MPMC Conduits ([`mpmc_sharded_conduit.hpp`](../../../include/slabflux/core/mpmc_sharded_conduit.hpp), [`mpmc_conduit.hpp`](../../../include/slabflux/core/mpmc_conduit.hpp))**:
  - `template <POD T, std::size_t RequestedSize, std::size_t NumLanes = 8> class alignas(64) mpmc_sharded_conduit` / `mpmc_conduit` (`NumLanes` must be power-of-two).
  - Decouples `std::atomic<std::size_t>* sequences_` from `T* data_` in `mmap`/`mlock` HugePage-backed lanes, with sticky CPU-local lane selection via `hardware_topology::get_current_cpu()`.
  - Methods: `try_push`, `push`, `try_pop`, `pop`, `push_batch`, `pop_batch` (AVX-512 8x8B batch copy), `occupancy()`, `approx_size()`, `invalidate_by_ptr(T)` (AVX-512/AVX2), plus `managed_data` / `scoped_ptr` overloads. `mpmc_conduit` also provides `bind_aphasic_horizon()` and `on_conduit_full_drop()`.
- **AVX2 Diffusion Matrices ([`spatial_diffusion_conduit.hpp`](../../../include/slabflux/core/spatial_diffusion_conduit.hpp), [`ordered_diffusion_conduit.hpp`](../../../include/slabflux/core/ordered_diffusion_conduit.hpp))**:
  - `template <typename T, std::size_t RequestedSize> class alignas(64)` (`Capacity` rounded up to power-of-two `>= 32`).
  - Uses a 1-byte atomic state grid (`STATE_EMPTY=0`, `STATE_RESERVED=1`, `STATE_READY=2`, `STATE_CLAIMED=3`) scanned 32 slots at a time via `_mm256_movemask_epi8`.
  - `spatial_diffusion_conduit` scatters threads by `std::thread::id` hash; `ordered_diffusion_conduit` maintains monotonic lazy `ingress_cursor_` and `egress_cursor_` with bitmask clipping to preserve FIFO order.
- **Flow Control & Rate Limiting ([`backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp), [`deterministic_policer.hpp`](../../../include/slabflux/core/deterministic_policer.hpp))**:
  - `template <uint64_t BurstLimit = 4096, uint64_t RefillRate = 100> class alignas(64) backpressure_valve`: token bucket with `refill(current_tsc)`, `try_ingest()`, `is_stalled()`, and `update(current, committed)`.
  - `class ingress_policer`: `ingress_policer(rate, burst)`, `replenish()`, `allow(uint64_t cost)` (CAS loop with exponential `_mm_pause()` backoff).
- **Zero-Copy Routers ([`round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp), [`round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp))**:
  - `round_robin_switch<T, NumOutputs>` (`bind_track`, `route(T*)`) and `round_robin_poller<T, NumInputs>` (`bind_track`, `poll()`).
- **LSN Reorder Buffer ([`hole_puncher.hpp`](../../../include/slabflux/core/hole_puncher.hpp))**:
  - `template <typename T, size_t WindowSize> class hole_puncher` (`WindowSize` must be power-of-two).
  - Methods: `insert(uint64_t lsn, const T& data)`, `mark_skipped(uint64_t lsn)`, `has_ready()`, `flush_ready(Func&&)`, `reset(uint64_t next_expected_lsn = 0)`, plus adaptive `jitter_recovery_policy()` and `decay_reorder_window()`.
- **Non-Temporal Streaming ([`non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp))**:
  - `StreamableVector` concept (`sizeof(V) == 32 || sizeof(V) == 64`).
  - `non_temporal_writer::stream_write(void* dst, VecT vec)` and `stream_write(void* dst, const void* src)`: issues `_mm512_stream_si512` or `_mm256_stream_si256` followed by `_mm_sfence()`, halting via `SLAB_HARDWARE_HALT()` on misaligned `dst`.

## 3. Integration & Constraints
- **Memory Residency**: All MPMC and diffusion conduits allocate via `mmap` (`MAP_POPULATE | MAP_LOCKED | MAP_HUGETLB | MAP_HUGE_2MB` with fallbacks) and `mlock` on POSIX, or `VirtualAlloc` on Windows.
- **Alignment**: Diffusion conduits require `Capacity % 32 == 0` for AVX2 scans; `non_temporal_writer::stream_write` requires `dst` aligned to `sizeof(VecT)`.
- **Headers**:
  - [`include/slabflux/core/mpmc_sharded_conduit.hpp`](../../../include/slabflux/core/mpmc_sharded_conduit.hpp)
  - [`include/slabflux/core/mpmc_conduit.hpp`](../../../include/slabflux/core/mpmc_conduit.hpp)
  - [`include/slabflux/core/spatial_diffusion_conduit.hpp`](../../../include/slabflux/core/spatial_diffusion_conduit.hpp)
  - [`include/slabflux/core/ordered_diffusion_conduit.hpp`](../../../include/slabflux/core/ordered_diffusion_conduit.hpp)
  - [`include/slabflux/core/backpressure_valve.hpp`](../../../include/slabflux/core/backpressure_valve.hpp)
  - [`include/slabflux/core/deterministic_policer.hpp`](../../../include/slabflux/core/deterministic_policer.hpp)
  - [`include/slabflux/bridge/round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp)
  - [`include/slabflux/bridge/round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp)
  - [`include/slabflux/core/hole_puncher.hpp`](../../../include/slabflux/core/hole_puncher.hpp)
  - [`include/slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp)
