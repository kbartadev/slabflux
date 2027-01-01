# SlabFlux Sys: Power Governor ([`power_governor.hpp`](../../../include/slabflux/sys/power_governor.hpp), [`uncore_lock.hpp`](../../../include/slabflux/sys/uncore_lock.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Modern CPUs transition idle cores into deep C-states (e.g., C6) and power-gate upper AVX-512/AVX2 vector lanes; waking a core from deep sleep or powering up wide SIMD units on the first hot-path burst introduces tens of microseconds of latency and frequency-transition stalls.
- **What It Is For & Where It Fits:** Prevents deep C-state entry via `/dev/cpu_dma_latency` (`lock_c_states()`) and warms wide SIMD execution units with dummy barriered vector stores (`warm_up_simd()` / `prime_vector_units()`). It is invoked during core and thread initialization by [`core.hpp`](../../../include/slabflux/core.hpp), [`sovereign_core.hpp`](../../../include/slabflux/sovereign_core.hpp), and [`sovereign_thread.hpp`](../../../include/slabflux/sys/sovereign_thread.hpp). Engineers should use it at startup on deterministic worker threads before entering latency-critical loops.

## 1. Architectural Overview
Modern CPUs dynamically scale frequencies and transition idle cores into deep C-states to conserve power; waking a core from deep sleep (e.g., C6) can incur tens of microseconds of latency. The `power_governor` class in namespace `slabflux::sys` provides two mechanisms to eliminate these latency spikes:

1. **SIMD Execution Unit Priming:** Executes dummy 512-bit (AVX-512) or 256-bit (AVX2) vector stores to warm up upper vector execution lanes and prevent initial frequency-transition stalls on the hot path.
2. **DMA Latency C-State Locking:** Opens `/dev/cpu_dma_latency` and writes a `0` microsecond latency target, keeping the file descriptor open for the lifetime of the process so the kernel PM QoS subsystem prevents deep C-state transitions.

## 2. Data Structures, Memory Layout & Alignment
- `enum class status`:
  - `primed`: Vector units were successfully warmed using AVX-512 or AVX2.
  - `unsupported`: Neither AVX-512F nor AVX2 is supported on the host CPU.
- **Stack Buffers in `prime_vector_units()`:**
  - AVX-512 path: `alignas(64) float dummy[16]` (64 bytes, 512-bit aligned).
  - AVX2 path: `alignas(32) float dummy[8]` (32 bytes, 256-bit aligned).
- **Process-Global State in `lock_c_states()`:**
  - `static int latency_fd`: Persistent file descriptor for `/dev/cpu_dma_latency` (initialized to `-1`).
  - `static std::mutex init_mutex`: Protects lazy initialization and writes to `latency_fd`.

## 3. Algorithms, Concurrency & Invariants
1. **Vector Unit Priming (`prime_vector_units()`):**
   - When compiled with `__AVX512F__`, probes `__builtin_cpu_supports("avx512f")` at runtime. If supported, executes `_mm512_setzero_ps()` and `_mm512_store_ps(dummy, zero)`, followed by a compiler memory barrier `asm volatile("" : : "m"(dummy) : "memory")` to prevent dead-store elimination, and returns `status::primed`.
   - Otherwise, probes `__builtin_cpu_supports("avx2")` at runtime, executes `_mm256_setzero_ps()` and `_mm256_store_ps(dummy, zero)` with the same compiler barrier, and returns `status::primed`.
   - If neither is supported, returns `status::unsupported`.
   - Runtime probing prevents `SIGILL` faults on older hardware.
2. **C-State Locking (`lock_c_states()`):**
   - Acquires `std::lock_guard<std::mutex>` over `init_mutex`, making concurrent calls thread-safe.
   - Lazily opens `/dev/cpu_dma_latency` with `O_WRONLY` if `latency_fd < 0`.
   - Writes `int32_t latency = 0` to `latency_fd`. The file descriptor intentionally remains open because closing `/dev/cpu_dma_latency` releases the PM QoS constraint in the Linux kernel.

## 4. Public API & Signatures
- `enum class power_governor::status { primed, unsupported }`
- `status power_governor::prime_vector_units() noexcept`: Probes runtime SIMD support (AVX-512F, then AVX2) and executes a dummy vector store to warm execution units.
- `static void power_governor::warm_up_simd() noexcept`: Convenience static wrapper that instantiates `power_governor` and invokes `prime_vector_units()`.
- `static void power_governor::lock_c_states() noexcept`: Thread-safely opens `/dev/cpu_dma_latency` (once) and writes `0` to prevent CPU deep sleep states.
