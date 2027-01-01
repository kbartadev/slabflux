# Foundation: Pipeline Lane ([`slabflux/core/pipeline_lane.hpp`](../../../include/slabflux/core/pipeline_lane.hpp))

## 1. Theoretical & Hardware Foundation
`pipeline_lane` encapsulates an isolated, single-threaded execution cell that couples batch ingress from a compile-time topology route policy with stream defragmentation, session state storage, and demultiplexed dispatch.

- **Cache-Isolated Session State**: The primary template embeds `transport::session_storage_registry<ProtocolState, 1024>` with `alignas(64)` directly inside the lane object, keeping session state local to the lane's execution thread without cross-core locking.
- **Batched Scalar & AVX2 Vector Dispatch**: Both `execute_tick()` and `execute_vector_stream()` pull up to 32 `core::tagged_pointer` items into an `alignas(64)` stack buffer via `topology_route.consume_batch_count(batch, 32)`.
  - `execute_tick()` uses `__restrict__` and `#pragma GCC unroll 32` (on GCC/Clang) to unroll scalar `core_demuxer.dispatch(...)` calls.
  - `execute_vector_stream()` processes aligned 4-element chunks with AVX2 (`_mm256_load_si256` -> `core_demuxer.dispatch_simd(simd_vector)` when `__AVX2__` is defined, with scalar fallback otherwise), followed by a scalar tail loop.
- **Threadless Downstream Specialization**: A partial specialization `pipeline_lane<void, void, BusinessLogic, core::tagged_pointer>` omits the defragmenter and session registry to dispatch `core::tagged_pointer` batches directly to `BusinessLogic` via `slabflux::core::demuxer<BusinessLogic>`.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/pipeline_lane.hpp`](../../../include/slabflux/core/pipeline_lane.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::pipeline_lane<ProtocolParser, ProtocolState, BusinessLogic, InboundEnvelope>`: owns `alignas(64) transport::session_storage_registry<ProtocolState, 1024> session_registry_` and `transport::tcp_stream_defragmenter<ProtocolParser, ProtocolState, BusinessLogic, InboundEnvelope> defragmenter_`.
  - `slabflux::core::pipeline_lane<void, void, BusinessLogic, core::tagged_pointer>`: lightweight specialization without defragmenter or session registry.
  - `execute_tick(RouteTopologyPolicy&)` and `execute_vector_stream(RouteTopologyPolicy&)`: batch-32 consume + `slabflux::core::demuxer` dispatch (scalar unrolled or 4-wide `_mm256_load_si256` AVX2).

## 3. References
1. **Flynn, M. J.** (1972). *Some Computer Organizations and Their Effectiveness*. IEEE Transactions on Computers.
2. **Levinthal, S.** (2009). *Performance Analysis Guide for Intel Core i7 Processor and Intel Xeon 5500 processors*. Intel Corporation.
3. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*.
