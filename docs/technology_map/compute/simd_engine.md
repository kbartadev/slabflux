# SlabFlux Compute: Branchless Engine ([`simd_engine.hpp`](../../../include/slabflux/compute/simd_engine.hpp))

## 1. Architectural Overview
Standard C++ event-processing loops rely on conditional branches (`if`/`else`), exception-based error unwinding, and scalar loops or `std::memset` for state clearing and key lookups. On low-latency hot paths, branch mispredictions flush the CPU pipeline, stack unwinding introduces unbounded latency spikes, and scalar operations produce variable cycle counts.

`branchless_engine` and `avx512_search_backend` form the deterministic compute execution core of a SlabFlux node, serving as the Sovereign Execution Motor that orchestrates state transformations, numerical sanitization, divergence traps, and egress signaling entirely without conditional branches (`if`/`else`) on the hot path. Positioned downstream of tick and mesh event ingestion (`tick_event`, `causal_mesh`), the engine integrates with `temporal_guard`, `divergence_analyzer`, `numerical_sanitizer`, `snapshot_engine`, and `replay_validator`, and routes egress or error states through `semiotic_tapestry`, `error_arbiter`, and `aphasic_horizon_`. Engineers use this component as the primary state-machine driver when constant-time AVX-512 execution, branchless control flow, and deterministic replay are required.

## 2. High-Density Search Backend
The underlying state is mapped via the `avx512_search_backend`:
- State arrays are strictly padded to `4096` bytes and scaled to multiples of 8 or 16 elements.
- It employs constant-time AVX-512 `_mm512_cmpeq_epi64_mask` lookups, executing 8 independent 64-bit key comparisons per CPU cycle.
- Memory segment zeroing uses `_mm512_storeu_si512` blocks, bypassing `std::memset` to guarantee cycle-exact execution profiles.

## 3. Divergence Traps and Drift Smoothing
The engine embeds real-time state analysis natively into the processing loop:
- **Divergence Traps**: Compares live SIMD lane states against a known-good reference `StateLogic` struct at specific Logical Sequence Numbers (LSN).
- **Drift Smoothing**: Dynamically adapts the precision threshold using an Exponential Moving Average (EMA) of the Mean Squared Error (MSE), mitigating false-positive alerts caused by subnormal float accumulation.

## 4. Teleological Agnosia Routing
Exceptions and explicit error handling are forbidden. If a numerical drift anomaly or logic validation fails, the engine generates an 8-bit `fray` token.
This token serves as an array index into the `aphasic_horizon_`, mapping execution immediately to a `No-Op` terminal void. Corrupted data structures silently phase out of the pipeline without triggering OS-level stack unwinds.

## API & Symbols Reference
- `struct origin_reset_event`
- `struct config_bridge`
- `struct divergence_trap`
- `using value_type`
- `using state_type`
- `using response_t`
- `using agnosia_sink_t`
- `clear_segment()`
- `on_event()`
- `on_tick()`
- `generate_response()`
- `find_index_avx512()`
- `update_drift_smoothing()`
- `execute_valid_egress()`
- `execute_void_egress()`
- `bind_tapestry()`
- `bind_error_arbiter()`
- `bridge()`
- `get_lsn()`
- `compute_health_sum()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/compute/path_guard.hpp`](../../../include/slabflux/compute/path_guard.hpp)
- [`slabflux/compute/temporal_guard.hpp`](../../../include/slabflux/compute/temporal_guard.hpp)
- [`slabflux/sys/tick_event.hpp`](../../../include/slabflux/sys/tick_event.hpp)
- [`slabflux/mesh/causal_mesh.hpp`](../../../include/slabflux/mesh/causal_mesh.hpp)
- [`slabflux/compute/divergence_analyzer.hpp`](../../../include/slabflux/compute/divergence_analyzer.hpp)
- [`slabflux/compute/snapshot_engine.hpp`](../../../include/slabflux/compute/snapshot_engine.hpp)
- [`slabflux/compute/replay_validator.hpp`](../../../include/slabflux/compute/replay_validator.hpp)
- [`slabflux/compute/numerical_sanitizer.hpp`](../../../include/slabflux/compute/numerical_sanitizer.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
