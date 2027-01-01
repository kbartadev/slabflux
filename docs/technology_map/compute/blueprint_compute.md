# Blueprint: Compute Architecture

**Headers:**
- [`include/slabflux/compute/vector_lane_512.hpp`](../../../include/slabflux/compute/vector_lane_512.hpp)
- [`include/slabflux/compute/physics_reactor.hpp`](../../../include/slabflux/compute/physics_reactor.hpp)
- [`include/slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp)
- [`include/slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp)

## 1. Architectural Role
The Compute subsystem executes deterministic, SIMD-accelerated state propagation, physics integration, non-temporal memory streaming, and zero-copy journal replay. It pairs compile-time vector width/alignment guards with AVX-512 and AVX2 intrinsics to keep hot-path state updates cache-aligned and free of heap allocation.

## 2. Core Components & API Quick-Reference
- **`slabflux::compute::vector_lane_512<size_t NumLanes = 64, bool StrictDIWE = true>`** (`alignas(64)`, `vector_lane_512.hpp`):
  - Enforces `PerfectSIMDUnroll<NumLanes, 16>` and `sizeof(int32_t) * NumLanes % 64 == 0`.
  - State: `alignas(64) int32_t states[NumLanes]{0}`, `int32_t alpha{922}`, `int32_t beta{102}`, `uint64_t last_lsn{0}`.
  - `void propagate(int32_t signal, uint64_t lsn = 0) noexcept` — Computes `(states[i] * alpha + signal * beta + 512) >> 10` across `NumLanes` using `_mm512_mullo_epi32`, `_mm512_add_epi32`, and `_mm512_srai_epi32`. When `StrictDIWE` is true, selects 4-way, 2-way, or 1-way unrolling via `DIWEnforceable<NumLanes, 16, ..., 32>`.
  - `void sync_state(const int32_t* __restrict__ sanctified_states_in, uint64_t lsn) noexcept` — Validates 64-byte alignment via `SLAB_SIMD_CHECK_ALIGNMENT_64` and copies state using `_mm512_stream_si512` followed by `_mm_sfence()`.
  - `SLAB_FORCE_INLINE void set_expected_identity(uint32_t) noexcept` — No-op preserved for API parity.
- **`slabflux::compute::physics_reactor` & `stimulus_event`** (`physics_reactor.hpp`):
  - `struct alignas(64) stimulus_event { float intensity; float confidence; stimulus_event(float i, float c); }`.
  - `class physics_reactor`: `static constexpr size_t STATE_SIZE = 16`, `alignas(64) float state_vector[16]{0.0f}`, `float viscosity`.
  - `explicit physics_reactor(float v = 0.0f)`
  - `void on(const stimulus_event& ev) noexcept` — Updates `state_vector` as `(state_vector + intensity * confidence) * (1.0f - viscosity)` using `_mm512_fmadd_ps`, `_mm512_sub_ps`, and `_mm512_mul_ps`.
  - `[[nodiscard]] float get_primary_state() const noexcept` — Returns `state_vector[0]`.
- **`slabflux::core::replay_saga<Payload>`** (`replay_saga.hpp`):
  - `explicit replay_saga(slabflux::compute::vector_lane_256<64>& eng, sf_node_ctx& ctx)`
  - `void execute(const char* path, uint64_t target_lsn = 0)` — Maps `path` read-only with `mmap(..., PROT_READ, MAP_SHARED | MAP_POPULATE, ...)` as `wire_frame_lsn<Payload>[]`, replays `engine_.propagate(static_cast<int32_t>(frame.payload), frame.lsn)` and `context_.commit(frame.lsn)`, and stops early if `target_lsn > 0 && frame.lsn >= target_lsn`.
- **`slabflux::core::non_temporal_writer`** (`non_temporal_writer.hpp`):
  - `concept StreamableVector<V> = (sizeof(V) == 32 || sizeof(V) == 64)`.
  - `vector_stream_traits<Width>` — Dispatches `Width == 64` to `_mm512_stream_si512` (when `__AVX512F__` is defined) and `Width == 32` to `_mm256_stream_si256`.
  - `template <StreamableVector VecT> static SLAB_FORCE_INLINE void stream_write(void* dst, VecT vec) noexcept` — Halts via `SLAB_HARDWARE_HALT()` if `dst` is not aligned to `sizeof(VecT)`, streams `vec`, and executes `_mm_sfence()`.
  - `static SLAB_FORCE_INLINE void stream_write(void* dst, const void* src) noexcept` — Loads and streams 64B (`__AVX512F__`), 32B (`__AVX2__`), or falls back to `std::memcpy(dst, src, 32)` + `_mm_sfence()`.

## 3. Integration & Constraints
- **Alignment**: `vector_lane_512::sync_state` requires 64-byte alignment on `sanctified_states_in` (unless `SLABFLUX_SIMD_NO_CHECKS` is configured); `non_temporal_writer::stream_write` requires `dst` to be aligned to `sizeof(VecT)` (32 or 64 bytes) or it triggers `SLAB_HARDWARE_HALT()`.
- **ISA Requirements**: `vector_lane_512` and `physics_reactor` unconditionally use AVX-512 intrinsics; `non_temporal_writer` selects AVX-512F, AVX2, or `memcpy` at compile time.
- **Headers & Related Docs**:
  - Headers: [`vector_lane_512.hpp`](../../../include/slabflux/compute/vector_lane_512.hpp), [`physics_reactor.hpp`](../../../include/slabflux/compute/physics_reactor.hpp), [`replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp), [`non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp)
  - Component & Foundation: [`foundation_compute.md`](foundation_compute.md), [`physics_reactor.md`](physics_reactor.md), [`vector_lane_engine.md`](vector_lane_engine.md), [`blueprint_replay_saga.md`](../core/blueprint_replay_saga.md)
