# SlabFlux RTE: Pipeline Warmer ([`pipeline_warmer.hpp`](../../../include/slabflux/rte/pipeline_warmer.hpp))

## 1. Architectural Overview
In low-latency and High-Frequency Trading systems, periods of network or market silence allow the CPU's L1 Instruction Cache (I-Cache) to evict hot-path code and its Branch Target Buffer (BTB) and branch predictor histories to go stale, while power-management states may downclock the core. When live wire traffic suddenly resumes, the first real events suffer severe "cold-hit" latency spikes from instruction-cache misses and branch mispredictions.

In `slabflux::rte`, `pipeline_warmer` is a pre-traffic conditioning utility that prevents these penalties by driving synthetic default-constructed `EventType` instances through an execution engine's silent path (`Engine::process_internal_silent`) before live traffic is admitted. Holding a non-owning reference (`Engine& engine_`) and stack-allocating a default-initialized `EventType dummy_event{}` during `warm_up()`, it sits between core initialization and live ingress (for example, paired with `slabflux/compute/simd_engine.hpp`) to pre-heat the instruction cache, branch predictor unit, and CPU frequency state on the target `Engine` without mutating persistent state such as the real LSN or journal. Engineers should invoke `warm_up()` synchronously on the engine's execution thread during startup or after idle gaps prior to enabling live dispatch.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename Engine, typename EventType> class pipeline_warmer`
- **Private Member:**
  - `Engine& engine_` — Non-owning reference to the target compute/dispatch engine.
- **Template Requirements:**
  - `EventType` must be default-constructible (`EventType dummy_event{}`).
  - `Engine` must provide `process_internal_silent(EventType*)` (or accept `&dummy_event`).

## 3. Algorithms, Concurrency & Invariants
`warm_up(size_t iterations)` performs the following sequence:
1. Logs `[SYSTEM] Starting physical warm-up (<iterations> cycles)...` to `std::cout`.
2. Instantiates `EventType dummy_event{}` on the stack.
3. Loops `iterations` times, invoking `engine_.process_internal_silent(&dummy_event)` on each iteration so that the hot path executes without affecting the real LSN or Journal.
4. Logs `[SYSTEM] Hardware is HOT. Ready for wire traffic.` to `std::cout`.

- **Invariant:** State isolation relies on `Engine::process_internal_silent(...)` refraining from mutating external/persistent state (LSN, journal, or live egress).

## 4. Public API & Signatures

### `template<typename Engine, typename EventType> class pipeline_warmer`
- `explicit pipeline_warmer(Engine& en)` — Binds the warmer to `en`.
- `void warm_up(size_t iterations)` — Runs `iterations` silent cycles of `engine_.process_internal_silent(&dummy_event)`.

## 5. Internal Dependencies
- [`slabflux/compute/simd_engine.hpp`](../../../include/slabflux/compute/simd_engine.hpp)
