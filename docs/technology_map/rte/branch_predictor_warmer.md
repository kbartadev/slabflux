# SlabFlux RTE: Branch Predictor Warmer ([`slabflux/rte/branch_predictor_warmer.hpp`](../../../include/slabflux/rte/branch_predictor_warmer.hpp))

## 1. Architectural Overview
When a deterministic engine starts handling live traffic after initialization or idle periods, cold Branch Target Buffers (BTB), branch history tables, and Instruction Cache (I-Cache) lines cause a burst of branch mispredictions and front-end pipeline stalls on the first real events, creating startup tail-latency spikes. Standard NOP padding neither trains branch history nor populates the engine's actual code paths.

`branch_target_synthesis` (`slabflux::rte`) is a stateless compile-time parameterized utility (`template <typename Engine> struct branch_target_synthesis`) that primes the CPU's BTB and I-Cache before live traffic ingestion begins. Calling `branch_target_synthesis<Engine>::prime(engine, iterations)` synchronously on the target core during single-threaded or core-pinned engine warm-up drives synthetic xorshift entropy through `engine.on_warming_pulse(seed)` on any engine implementing `on_warming_pulse(uint64_t)`, exercising non-linear execution pulses with zero heap allocation, zero internal state, and `noexcept` guarantees before opening live ingress.

## 2. Data Structures, Memory Layout & Alignment
- `template <typename Engine> struct branch_target_synthesis` — Stateless struct containing only the static hot-path priming method `prime()`.
- **Engine Contract**: The `Engine` template parameter must expose `on_warming_pulse(uint64_t seed)` callable on a mutable `Engine&` reference.

## 3. Algorithms, Concurrency & Invariants
- **Deterministic Xorshift Entropy Synthesis (`prime`)**:
  1. Initializes a 64-bit PRNG state `uint64_t seed = 0x51ABF10ULL;`.
  2. Executes `iterations` cycles (default `4096`):
     - Updates `seed` via 64-bit xorshift (`seed ^= (seed << 13); seed ^= (seed >> 7); seed ^= (seed << 17);`) to drive branch variability and exercise distinct jump outcomes in the CPU's BTB and branch history tables.
     - Invokes `engine.on_warming_pulse(seed)` to execute actual engine code paths with synthetic data.
     - Executes `_mm_pause()` on each iteration for interconnect stabilization.
- **Invariants**: `iterations` should be `> 0` to perform warming; passing `0` results in a no-op loop.

## 4. Public API & Signatures
- `template <typename Engine> struct branch_target_synthesis`
  - `static SLAB_HOT void prime(Engine& engine, size_t iterations = 4096) noexcept`
    - **Parameters**: `engine` — target logic engine satisfying the `on_warming_pulse(uint64_t)` contract; `iterations` — number of synthetic warming pulses (default `4096`).
    - **Exception Guarantee**: `noexcept`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
