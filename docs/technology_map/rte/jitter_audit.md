# SlabFlux RTE: Jitter Audit ([`slabflux/rte/jitter_audit.hpp`](../../../include/slabflux/rte/jitter_audit.hpp))

## 1. Architectural Overview
Standard OS environments introduce unpredictable execution stalls on CPU cores via timer interrupts, scheduler preemption, System Management Interrupts (SMIs), Non-Maskable Interrupts (NMIs), and frequency scaling. Even when a thread is pinned to an isolated core (`isolcpus` / `pthread_setaffinity_np`), misconfigured kernel parameters or firmware SMIs can silently cause multi-microsecond latency spikes that violate deterministic tail-latency budgets.

In `slabflux::rte`, `jitter_audit` is a lightweight post-ignition diagnostic and validation utility that measures the "silence" (absence of OS interrupts, SMI/NMI stalls, or frequency/scheduling disturbances) on the local CPU core using 1,000,000 back-to-back hardware timestamp counter (`__rdtsc()`) reads. Implemented as a stateless class with a single `static` `noexcept` method, zero heap allocations, and no persistent state, it runs directly on an isolated core to quantify worst-case cycle latency spikes. Engineers should run `jitter_audit::measure_max_jitter()` after core isolation and thread pinning—and before entering the live `node_runtime` poll loop—to verify that the host core is free of OS or firmware interference.

## 2. Data Structures, Memory Layout & Alignment

### `class jitter_audit`
- Stateless class with public static member `measure_max_jitter()`.
- No member fields, custom alignment, or `static_assert` constraints.

## 3. Algorithms, Concurrency & Invariants
`measure_max_jitter()` executes a tight loop of `1'000'000` iterations:
1. Reads `uint64_t t1 = __rdtsc();`
2. Immediately reads `uint64_t t2 = __rdtsc();`
3. Updates `max_diff = std::max(max_diff, t2 - t1);`
4. Returns `max_diff` in CPU cycles.

- **Invariants & Hardware Notes:** Relies on `<x86intrin.h>` (`__rdtsc()`). Assumes an x86/x86_64 target with an invariant/constant-rate TSC if cycle deltas are interpreted against wall-clock time. Note that `__rdtsc()` is not a serializing instruction (unlike `RDTSCP` or `LFENCE; RDTSC`), so back-to-back reads primarily capture pipeline latency plus any OS preemption, interrupt, or SMI stall occurring between the two reads.

## 4. Public API & Signatures

### `class jitter_audit`
- `static uint64_t measure_max_jitter() noexcept` — Executes 1,000,000 back-to-back `__rdtsc()` measurements and returns the maximum observed delta (`t2 - t1`) in cycles.
