# Blueprint: cache_demotion.hpp

## 1. Architectural Role

This subsystem covers hardware-level cache topology control, non-temporal PCIe streaming, and accelerator/offload interfaces across CPU, GPU, and SmartNIC/FPGA boundaries:

- **Cross-Platform Intrinsics (`intrinsics.hpp`)**: Provides bit-manipulation helpers, spin-loop pauses, byte-swapping, and `_mm_prefetch` locality hints (`T0`, `T1`, `T2`, `NTA`).
- **CPU–GPU PCIe Streaming (`isomorphic_matrix_bridge.hpp`)**: Streams 64-byte `emission_slot` descriptors directly to PCIe Write-Combining Buffers (WCB) via AVX-512 non-temporal stores (`_mm512_stream_si512` + `_mm_sfence()`), bypassing CPU L1 cache, and polls 64-byte `response_slot` completions on an isolated thread.
- **GPU-Side Continuous Evaluator (`evaluating_cell.hpp`)**: Executes a phase-synchronized polling loop over 128-byte GPU L2 cache-sector-aligned `spatial_register` structs.
- **SmartNIC/FPGA Offload (`fpga_offload.hpp`)**: Defines the `offload_stats` telemetry struct and `fpga_bridge` stub for hardware-accelerated ingress.

> Note: `_mm_cldemote` is not used in these headers; cache-bypassing emission is handled via AVX-512 non-temporal streaming (`_mm512_stream_si512`) and `_mm_prefetch(..., _MM_HINT_NTA)`.

## 2. Core Components & API Quick-Reference

### `isomorphic_matrix_bridge.hpp` (`slabflux::gpu`)
- `inline constexpr std::size_t MATRIX_LANES = 128` (power-of-two lane count for bitmask wrap-around).
- `struct alignas(CACHE_LINE_SIZE) emission_slot` (`sizeof == 64`): `tensor_a_ptr`, `tensor_b_ptr`, `result_ptr`, `dimension_x`, `dimension_y`, `operation_code`, `reserved_padding[3]`, `phase_tag`.
- `struct alignas(CACHE_LINE_SIZE) response_slot` (`sizeof == 64`): `result_ptr`, `integrity_hash`, `reserved_padding[5]`, `phase_tag`.
- `class isomorphic_matrix_bridge`:
  - `explicit isomorphic_matrix_bridge(emission_slot* mapped_pcie_memory) noexcept`
  - `void stream_evaluation_state(uint64_t t_a, uint64_t t_b, uint64_t res, uint32_t dx, uint32_t dy, uint32_t op) noexcept`: Stages a 64B `emission_slot` on the stack, streams it to `emission_plane_[target_lane]` with `_mm512_stream_si512`, and issues `_mm_sfence()`.
- `template <typename IngressConduit> class gpu_ingress_poller`:
  - `gpu_ingress_poller(response_slot* mapped_response_memory, IngressConduit* conduit) noexcept`
  - `void poll_sweep() noexcept`: Scans all `MATRIX_LANES` with acquire loads on `phase_tag`, issues `_mm_lfence()`, and calls `deterministic_conduit_->try_push(completed_result_ptr)`.

### `evaluating_cell.hpp` (`slabflux::hw`)
- `inline constexpr uint32_t PHASE_KILL = 0xFF`
- `inline constexpr std::size_t GPU_CACHE_SECTOR_SIZE = 128`
- `struct alignas(GPU_CACHE_SECTOR_SIZE) spatial_register` (`sizeof == 128`): `float payload_matrix[30]`, `uint32_t diagnostic_hash`, `uint32_t phase_tag`.
- `template <typename MathFunctor> class evaluating_cell`:
  - `evaluating_cell(spatial_register* source_a, spatial_register* source_b, spatial_register* destination) noexcept`
  - `void continuous_evaluation_loop() noexcept`: Polls `input_a_->phase_tag` and `input_b_->phase_tag` (exiting on `PHASE_KILL`), invokes `MathFunctor::compute(...)`, sets `diagnostic_hash = expected_phase_ ^ 0xCAFEBABE`, and release-stores `output_->phase_tag`. Uses `s_sleep 1` (`__AMDGCN__`) or `nanosleep.u32 32;` (`__NVPTX__`) on idle spins.

### `intrinsics.hpp` (`slabflux::hw`)
- `prefetch_locality` (`LOW`, `MEDIUM`, `HIGH`, `NTA`) and `prefetch<L>(const void* addr) noexcept`
- `ctz32`, `ctz64`, `tzcnt_32`, `tzcnt_64`, `popcount64`, `cpu_pause()`, `bswap64()`, `SLAB_UNROLL_8`

### `fpga_offload.hpp` (`slabflux::hw`)
- `struct offload_stats { uint64_t dropped_bad_checksums; uint64_t hardware_sequenced_events; }`
- `class fpga_bridge` (currently an empty placeholder for SmartNIC MMIO registers).

## 3. Integration & Constraints

- **Alignment & ISA**: `emission_slot` and `response_slot` require 64-byte alignment (`CACHE_LINE_SIZE`) and `stream_evaluation_state` requires AVX-512F (`_mm512_load_si512` / `_mm512_stream_si512`). `spatial_register` requires 128-byte alignment (`GPU_CACHE_SECTOR_SIZE`).
- **Phase Wrap-Around**: Both `isomorphic_matrix_bridge` and `evaluating_cell` use 8-bit phase tags (`1..0xFF`, skipping `0` as vacuum state; `evaluating_cell` also reserves `PHASE_KILL = 0xFF`).
- **Thread Isolation**: `gpu_ingress_poller::poll_sweep()` is designed to run on a dedicated OS thread decoupled from the deterministic CPU core via `IngressConduit::try_push`.
- **Headers**:
  - [`evaluating_cell.hpp`](../../../include/slabflux/hw/evaluating_cell.hpp)
  - [`fpga_offload.hpp`](../../../include/slabflux/hw/fpga_offload.hpp)
  - [`intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
  - [`isomorphic_matrix_bridge.hpp`](../../../include/slabflux/hw/isomorphic_matrix_bridge.hpp)
- **Sibling Docs**: [foundation_cache_demotion.md](foundation_cache_demotion.md), [cache_demotion.md](cache_demotion.md), [isomorphic_matrix_bridge.md](isomorphic_matrix_bridge.md), [fpga_offload_foundation.md](fpga_offload_foundation.md), [intrinsics.md](intrinsics.md)
