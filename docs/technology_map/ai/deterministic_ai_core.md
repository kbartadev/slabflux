# SlabFlux AI: Deterministic AI Core ([`deterministic_ai_core.hpp`](../../../include/slabflux/ai/deterministic_ai_core.hpp))

## 1. Architectural Overview
The `deterministic_ai_core` (`slabflux::ai`) is SlabFlux's fixed-shape, zero-branching, O(1) SIMD inference and state-update engine. Standard inference frameworks and `libm` transcendental functions (`std::exp`, `std::tanh`) exhibit platform-dependent floating-point drift, branch mispredictions on activation functions, and unpredictable latency from dynamic memory allocation and scalar NaN/Infinity exception handling. In a replicated deterministic mesh, even a 1-ULP divergence or a single branch-induced stall breaks cross-node state parity.

Designed to run neural network and machine learning updates synchronously within the deterministic execution mesh, `deterministic_ai_core` consumes `cognitive_stimulus` inputs, updates aligned `memory_state` and `weight_matrix` buffers using `constexpr` activation approximations (`fast_inference_policy`, `fixed_point_policy`) and vectorized CPU/GPU offload (`gpu_accelerator`), and records tensor anomalies into `semiotic_tapestry` via `aphasic_horizon_` without scalar branching—enforcing identical results across nodes.

## 2. Invariant Activation Policies
The engine eliminates `libm` dependencies (which vary across platforms) by using `constexpr`-ready, branchless approximations of transcendental functions, such as the 3rd-order minimax Sigmoid approximation.

## 3. Heterogeneous Tiered Offload
The core evaluates the tensor `CAPACITY` at compile-time:
- **CPU Mesh**: For smaller tensors, it unrolls into AVX-512 or AVX2 `_mm512_fmadd_ps` instruction streams.
- **GPU Offload**: For massive state updates (e.g., > 1 million parameters), the compiler natively routes the execution through the `gpu_accelerator` boundary, invoking asynchronous CUDA/HIP kernels without blocking the CPU hot-path.

## 4. Numerical Sanitization
To prevent NaN or Infinity values from destroying the state matrix, the core uses the `numerical_sanitizer`. It performs differential cleansing using bit-masks, replacing poisoned tensor lanes with a configured baseline or a neighbor-weighted interpolation, entirely avoiding scalar `if/else` checks.

## API & Symbols Reference
- `struct origin_reset_event`
- `struct tensor_shape`
- `struct fast_inference_policy`
- `struct fixed_point_policy`
- `using value_type`
- `using agnosia_sink_t`
- `activate()`
- `sigmoid()`
- `mul()`
- `execute_valid_inference()`
- `execute_void_inference()`
- `bind_tapestry()`
- `load_weights()`
- `compute_stream_internal()`
- `compute_stream()`

## Internal Dependencies
- [`slabflux/sys/gpu_accelerator.hpp`](../../../include/slabflux/sys/gpu_accelerator.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/ai/cognitive_stimulus.hpp`](../../../include/slabflux/ai/cognitive_stimulus.hpp)
- [`slabflux/mesh/causal_mesh.hpp`](../../../include/slabflux/mesh/causal_mesh.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
