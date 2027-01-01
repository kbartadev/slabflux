# SlabFlux AI: Cognitive Synapse ([`cognitive_synapse.hpp`](../../../include/slabflux/hft/cognitive_synapse.hpp))

## 1. Architectural Overview
The `cognitive_synapse` acts as the sensory ingress boundary between raw network or market-data payloads (`simd_parser`, `uring_shim`) and the AI/reactor execution engine (`deterministic_ai_core`, `zero_copy_egress`). Standard machine learning runtimes assemble input tensors via heap-allocated buffers and dynamic graph dispatch before running inference, which introduces non-deterministic allocator latency and kernel/user-space copy overhead on the hot path—making sub-microsecond response budgets impossible in low-latency trading and reactive pipelines.

In HFT and algorithmic environments, market data (ticks, quotes) must be translated into normalized neural inputs with absolute minimal latency. `cognitive_synapse` executes this translation as an O(1), zero-allocation projection mapping: it extracts discrete tokens from inbound frames without heap allocation, triggers inference, and dispatches pre-baked egress responses when an actionable decision token is produced. Note that `cognitive_synapse.hpp` is currently gated behind `SLABFLUX_ENABLE_LEGACY` as a legacy prototype referencing the removed `BaseEngineRunner`; use it as a reference or when porting legacy reactor integrations.

## 2. In-Flight Tensor Materialization
Standard ML frameworks (TensorFlow, PyTorch) require developers to assemble large input tensors on the heap before submitting them to the inference engine. This allocation destroys deterministic timelines.

The `cognitive_synapse` abandons this:
- Incoming market events (e.g., `TradeTick`) are routed through the `pipeline` dispatcher directly to the synapse handler.
- The synapse instantly translates the financial parameters (Price, Size, Side) into a highly compressed `cognitive_stimulus` token.
- This token embeds both the absolute normalized value (`raw_token`) and a statistical certainty weight (`confidence`).

## 3. Mixture-of-Experts (MoE) Routing
Rather than blindly blasting every market tick to every neuron, the synapse implements sparse routing via `moe_spark` payloads.
- It evaluates the input against a pre-compiled array of thresholds (e.g., identifying high-volatility micro-bursts vs. stable mean-reversion states).
- It targets specific expert shards within the AI state matrix, utilizing the `pipeline`'s tag-based SFINAE routing to trigger only the subset of the vector lanes necessary to evaluate the state.

## 4. Zero-Contention State Updates
Because the `cognitive_stimulus` is a trivially copyable, `alignas(64)` POD structure, it can be passed via `spsc_conduit` without requiring locks. The AI core consumes the stimulus and diffuses it through the weight matrix using AVX-512 FMA instructions, achieving continuous learning and state updates without halting the primary market data ingestion loop.

## API & Symbols Reference
- `initialize_template()`
- `on_fast_path()`
- `extract_token_fast()`
- `pulse_reactor()`
- `is_actionable()`
- `get_trade_template()`

## Internal Dependencies
- [`slabflux/io/uring_shim.hpp`](../../../include/slabflux/io/uring_shim.hpp)
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- [`slabflux/io/simd_parser.hpp`](../../../include/slabflux/io/simd_parser.hpp)
- [`slabflux/hft/zero_copy_egress.hpp`](../../../include/slabflux/hft/zero_copy_egress.hpp)
