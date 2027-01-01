# Foundation: Cache Management & Non-Temporal Bypass

> **Header status:** `include/slabflux/hw/cache_demotion.hpp` is not present in the codebase. Cache locality control, non-temporal streaming (L1 cache bypass), and cache-sector alignment are implemented across the `slabflux/hw/` headers listed below.

## 1. Theoretical & Hardware Foundation
On modern x86-64 and GPU architectures, streaming large or transient control structures through the L1 data cache evicts hot working-set lines and increases cache-miss latency:

- **Explicit Cache Prefetching & Non-Temporal Hints**: Hardware prefetch intrinsics (`_mm_prefetch` with `_MM_HINT_T0`, `_MM_HINT_T1`, `_MM_HINT_T2`, and `_MM_HINT_NTA`) allow software to stage upcoming lines into target cache levels or mark transient streams as non-temporal.
- **AVX-512 Non-Temporal Streaming to PCIe WCB**: Writing 64-byte cache-aligned descriptors via `_mm512_stream_si512` followed by `_mm_sfence()` bypasses the CPU cache hierarchy and flushes directly through write-combining buffers (WCB) to PCIe-mapped device memory.
- **Cache-Sector Alignment & Spin-Wait Mitigation**: Aligning CPU-side descriptors to 64 bytes (`CACHE_LINE_SIZE`) and GPU-side registers to 128 bytes (`GPU_CACHE_SECTOR_SIZE`) prevents false sharing, while architecture-specific pause/sleep instructions (`_mm_pause`, `s_sleep 1`, `nanosleep.u32`) reduce bus contention during polling.

## 2. Grounding in Codebase
- [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp):
  - `slabflux::hw::prefetch_locality` (`LOW`, `MEDIUM`, `HIGH`, `NTA`), `prefetch<L>(const void*)` (wrapping `_mm_prefetch`), and `cpu_pause()` (`_mm_pause()` / `__builtin_ia32_pause()`).
- [`include/slabflux/hw/isomorphic_matrix_bridge.hpp`](../../../include/slabflux/hw/isomorphic_matrix_bridge.hpp):
  - `slabflux::gpu::emission_slot` and `response_slot` (`alignas(CACHE_LINE_SIZE)`, `sizeof == 64`, `MATRIX_LANES = 128`).
  - `isomorphic_matrix_bridge::stream_evaluation_state(...)`: Loads a 64-byte `emission_slot` with `_mm512_load_si512`, streams it via `_mm512_stream_si512`, and serializes with `_mm_sfence()`.
  - `gpu_ingress_poller::poll_sweep()`: Polls `phase_tag` with `__atomic_load_n(..., __ATOMIC_ACQUIRE)` and `_mm_lfence()`.
- [`include/slabflux/hw/evaluating_cell.hpp`](../../../include/slabflux/hw/evaluating_cell.hpp):
  - `slabflux::hw::GPU_CACHE_SECTOR_SIZE` (`128`), `spatial_register` (`alignas(128)`, `sizeof == 128`), and `evaluating_cell<MathFunctor>` using acquire/release atomics and `s_sleep 1` (`__AMDGCN__`) / `nanosleep.u32 32;` (`__NVPTX__`).
- [`include/slabflux/hw/fpga_offload.hpp`](../../../include/slabflux/hw/fpga_offload.hpp):
  - `slabflux::hw::offload_stats` and `fpga_bridge` stub for SmartNIC/FPGA ingress offload.

## 3. References
1. **Intel Corporation**. *Intel Architecture Instruction Set Extensions and Future Features*.
2. **Drepper, U.** (2007). *What Every Programmer Should Know About Memory*. (Cache hierarchies, prefetching, and non-temporal stores).
