# SLABFLUX AI Technology Map: Index

## Overview
- **Why it exists:** Standard machine learning runtimes introduce unacceptable tail-latency jitter through dynamic memory allocation, OS thread scheduling, branching control flow, and non-deterministic transcendental math calls. The `ai` subsystem provides allocation-free, branchless, O(1) SIMD inference primitives with bit-exact cross-node parity.
- **How it fits in SlabFlux:** Positioned in the **Domain Compute & State** layer (`slabflux::ai`), it consumes normalized market or semantic inputs from HFT ingress boundaries (`cognitive_synapse`), executes deterministic SIMD state updates inside the hot-path loop (`deterministic_ai_core`), and maintains replay and cluster parity without leaving the zero-allocation execution model.

## 1. Machine Learning Inference
- Integration map for executing branchless ML inferences (e.g., AVX tensor approximations) inside the deterministic loop.

## 2. Components & Additional References
- [AI Blueprint](./blueprint_ai.md) | [Foundation](./foundation_ai.md) — Integration quick-reference and hardware/cache-line rationale for deterministic AI inference and `cognitive_stimulus` geometry.
- [Cognitive Stimulus Docs](./cognitive_stimulus.md) | [Foundation](./cognitive_stimulus_foundation.md) — 64-byte cache-aligned input payload representing an inbound semantic event that triggers deterministic inference.
- [Cognitive Synapse Docs](./cognitive_synapse.md) — Sensory ingress boundary (`slabflux/hft/cognitive_synapse.hpp`) translating market ticks and quotes into normalized neural inputs.
- [Deterministic AI Core Docs](./deterministic_ai_core.md) | [Foundation](./deterministic_ai_core_foundation.md) — Zero-branching, O(1) SIMD inference engine executing synchronous neural and ML state updates with cross-node parity.
