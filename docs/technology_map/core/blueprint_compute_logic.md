# Blueprint: Branchless Scaling Logic Architecture

## 1. Architectural Role
Provides branch-predictor-friendly data-parallel compute execution, lock-free O(1) fan-out/fan-in routing across SPSC/MPMC conduits, and deterministic fault injection for verifying recovery paths.

## 2. Core Components & API Quick-Reference

- **Vector Lane Engine ([`vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp))**:
  - `template <typename KernelGraph, typename T, size_t Capacity, bool StrictDIWE = true> class alignas(64) vector_lane_engine`
  - `execute() noexcept`: Runs `KernelGraph::template compute<Vec>(v_m, v_i, v_p)` across `memory_state_`, `input_stream_`, and `parameters_`. Under `StrictDIWE`, uses `DIWEnforceable` to select 4x, 2x, or 1x unrolled AVX-512 (`__m512`, 16 floats/lane) or AVX2 (`__m256`, 8 floats/lane) blocks, gated by `SLAB_SIMD_SANITIZE_NUMERICS` checks (`SLAB_SIMD_SANITIZE_FLOATS_512` / `SLAB_SIMD_SANITIZE_FLOATS_256`). Falls back to a scalar `#pragma GCC unroll 4` loop for non-`float` types or non-SIMD targets.
  - `reset_state() noexcept`: Zeroes `memory_state_` using `_mm512_store_ps`, `_mm256_store_ps`, or scalar writes.
- **Fan-Out Load Balancer ([`round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp))**:
  - `template <typename T, std::size_t NumOutputs> class alignas(64) round_robin_switch`
  - `template <typename Conduit> void bind_track(std::size_t index, Conduit& conduit) noexcept` — Binds an output conduit's `try_push(T*)`.
  - `bool route(T* raw_ptr) noexcept` — Probes up to `NumOutputs` bound conduits starting at `next_`, advancing `next_` with conditional wrap-around (`(idx + 1 == NumOutputs) ? 0 : idx + 1`). Returns `false` if `raw_ptr == nullptr` or all conduits are full.
- **Fan-In Multiplexer ([`round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp))**:
  - `template <typename T, std::size_t NumInputs> class alignas(64) round_robin_poller`
  - `template <typename Conduit> void bind_track(std::size_t index, Conduit& conduit) noexcept` — Binds an input conduit's `try_pop(T*&)`.
  - `T* poll() noexcept` — Probes up to `NumInputs` bound conduits starting at `next_`, advancing `next_` only on a successful pop. Returns `nullptr` when all inputs are empty.
- **Chaos Fault Injector ([`chaos_engine.hpp`](../../../include/slabflux/supplemental/chaos_engine.hpp))**:
  - `namespace slabflux::supplemental { class chaos_engine; }`
  - `void set_probabilities(float drop, float corrupt)` — Configures packet drop and payload bit-flip probabilities (`[0.0f, 1.0f]`).
  - `template <typename T> bool process_outgoing(core::wire_frame_lsn<T>& frame)` — Uses `std::mt19937` to randomly drop the frame (returning `false`) or XOR-flip one byte (`^= 0xFF`) in `frame.payload`.

## 3. Integration & Constraints
- **Alignment & False Sharing**: `vector_lane_engine`, `round_robin_switch`, and `round_robin_poller` are `alignas(64)`, with `next_` cursors in the switch and poller isolated on their own 64-byte boundary.
- **Zero-Copy Routing**: `round_robin_switch` and `round_robin_poller` type-erase `Conduit*` + function pointer per slot and never dereference `T*` during transit.
- **Headers**:
  - [`include/slabflux/compute/vector_lane_engine.hpp`](../../../include/slabflux/compute/vector_lane_engine.hpp)
  - [`include/slabflux/bridge/round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp)
  - [`include/slabflux/bridge/round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp)
  - [`include/slabflux/supplemental/chaos_engine.hpp`](../../../include/slabflux/supplemental/chaos_engine.hpp)
