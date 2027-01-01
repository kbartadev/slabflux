# Blueprint: Core Compute Architecture

## 1. Architectural Role
The core compute layer eliminates virtual dispatch (`vtable`s) and heap-backed object graphs in favor of compile-time pipeline composition, Structure-of-Arrays (SoA) memory layouts, branchless tag demultiplexing, and explicit AVX2/AVX-512 vectorization.

## 2. Core Components & API Quick-Reference

- **Unified Pipeline Integration ([`pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp))**:
  - Aggregates `typelist_algebra.hpp`, `ancestor_expansion.hpp`, `inverse_priority.hpp`, `phase_engine.hpp`, `context_vault.hpp`, `signature_router.hpp`, and `dispatch_unroller.hpp`.
  - Exposes `slabflux::core::pipeline<Handlers...>` (defined in `dispatch_unroller.hpp`).
- **Vector Lane Engine ([`vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp))**:
  - `template <typename KernelGraph, typename T, size_t Capacity, bool StrictDIWE = true> class alignas(64) vector_lane_engine`
  - Enforces `Capacity > 0`, `SimdCompatibleData<T>`, and `(sizeof(T) * Capacity) % 64 == 0`.
  - Buffers: `alignas(64)` `memory_state_[Capacity]`, `input_stream_[Capacity]`, `parameters_[Capacity]`.
  - Methods: `state()`, `inputs()`, `parameters()`, `set_expected_identity(uint32_t)`, `execute()`, `reset_state()`.
  - `execute()` dispatches 4x/2x/1x unrolled AVX-512 (`__m512`) or AVX2 (`__m256`) loops via `DIWEnforceable` when `T` is `float`, with a scalar `#pragma GCC unroll 4` fallback.
- **SIMD Traversal Synthesis ([`simd_engine.hpp`](../../../include/slabflux/core/simd_engine.hpp))**:
  - `template <typename T, size_t Total> struct vector_traversal_synthesis`: selects `StepSize = 16` (`__AVX512F__`) or `8` (AVX2) and runs `execute(target, source, kernel)` using `compute::hardware_vector_traits<StepSize>`.
  - `class simd_engine`: `update_positions(entity_component_slab<1024>& slab, float dt)` updates `pos_x` using `_mm512_fmadd_ps` / `_mm256_fmadd_ps`.
- **Static Tag Demuxer ([`demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp))**:
  - `DemuxableEvent` concept (`T::ID` convertible to `uint16_t`).
  - `template <DemuxableEvent... SupportedEvents> struct demuxer`: `route(tagged_pointer tp, PipelineType& pipe)` and nested `instance<PipelineType>` with `dispatch(tagged_pointer)` and `dispatch_simd(__m256i)`.
- **Causal Entity & SoA Slab ([`causal_entity.hpp`](../../../include/slabflux/core/causal_entity.hpp), [`entity_slab.hpp`](../../../include/slabflux/core/entity_slab.hpp))**:
  - `SovereignStateMachine<T, EntityType>` concept requiring `sm.transition(e, tick) -> void`.
  - `template <typename StateMachine = null_logic> struct alignas(64) causal_entity` (alias `causal_tensor_entity = causal_entity<null_logic>`): holds `next_free_idx`, `std::atomic<uint8_t> ownership_mask`, `expiry_tick`, `generate_tai_time()` (via `std::chrono::tai_clock::now()`), `entity_id`, `parent_id`, `std::atomic<uint32_t> child_active_mask`, `StateMachine logic`, `pulse(uint64_t)`, and `alignas(64) float data[1024]`.
  - `template <size_t EntityCount> struct alignas(64) entity_component_slab`: enforces `EntityCount % 16 == 0`; stores SoA arrays `pos_x`, `pos_y`, `vel_x`, `vel_y` (`float[EntityCount]`) and `uint16_t active_mask[EntityCount / 16]`.

## 3. Integration & Constraints
- **Alignment**: `vector_lane_engine`, `causal_entity`, and `entity_component_slab` are `alignas(64)` to match 64-byte cache lines and AVX-512 register widths.
- **Compile-Time Contracts**: `demuxer::route` statically asserts that `PipelineType` implements `dispatch(SupportedEvents&)` for every event in `SupportedEvents...`.
- **Headers**:
  - [`include/slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)
  - [`include/slabflux/compute/vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp)
  - [`include/slabflux/core/simd_engine.hpp`](../../../include/slabflux/core/simd_engine.hpp)
  - [`include/slabflux/core/demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp)
  - [`include/slabflux/core/causal_entity.hpp`](../../../include/slabflux/core/causal_entity.hpp)
  - [`include/slabflux/core/entity_slab.hpp`](../../../include/slabflux/core/entity_slab.hpp)
