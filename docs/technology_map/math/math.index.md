# SLABFLUX Math Technology Map: Index

**Why it exists:** The `math` subsystem guarantees bit-reproducible, constant-time arithmetic across heterogeneous x86-64 CPUs by replacing runtime floating-point drift and variable-latency hardware division (`IDIV`) with fixed-point scaling, compile-time reciprocal division, and SIMD FMA policies.
**How it fits into SlabFlux:** It underpins quantitative pricing, risk calculations, and vectorized compute lanes (`slabflux::math` and `slabflux::compute::policies`), while its transport reference links to wire framing and SIMD stream parsing primitives.

## 1. Vectorized Calculus
- Dedicated folder for AVX/SIMD quantitative pricing models.

## 2. Components & Additional References
- [Fixed Math Docs](./fixed_math.md) — Integer-backed fixed-point scaling and compile-time metaprogramming in `fixed_math.hpp` to prevent cross-platform rounding divergence.
- [Math Docs](./math.md) — Reference for `fixed_topology_synthesis`, constant-time `fast_div`, and AVX2/AVX-512 FMA compute policies (`ai_exponential_decay`, `physics_viscosity_integration`).
- [Transport Docs](./transport.md) — Overview of cache-aligned wire framing (`wire_protocol.hpp`), `session_context`, SIMD delimiter scanning, and `tcp_stream_defragmenter`.
