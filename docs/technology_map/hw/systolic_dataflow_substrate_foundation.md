# Foundation: Systolic Spatial Dataflow Substrate ([`slabflux/hw/evaluating_cell.hpp`](../../../include/slabflux/hw/evaluating_cell.hpp))

## 1. Theoretical & Hardware Foundation
`evaluating_cell` implements a persistent, data-driven spatial evaluation loop in GPU VRAM rather than launching per-operation kernels:

- **128-Byte GPU L2 Cache Sector Alignment**: Modern GPU L2 cache sectors are 128 bytes wide. Aligning and sizing each `spatial_register` to exactly 128 bytes (`GPU_CACHE_SECTOR_SIZE = 128`) isolates producer/consumer cells to distinct cache sectors, preventing false sharing and unnecessary coherence traffic across VRAM.
- **Zero-Abstraction Acquire/Release Intrinsics**: Using compiler builtins (`__atomic_load_n(..., __ATOMIC_ACQUIRE)` and `__atomic_store_n(..., __ATOMIC_RELEASE)`) avoids `std::atomic_ref` abstraction overhead on GPU targets (NVPTX/AMDGCN), with a `volatile` + compiler-barrier (`asm volatile("":::"memory")`) fallback for non-GCC/Clang toolchains.
- **Wait-Free Monotonic Phase Tagging**: Input readiness (`input_a_->phase_tag == expected_phase_ && input_b_->phase_tag == expected_phase_`) and output publication (`output_->phase_tag = expected_phase_`) use an 8-bit wrap-around sequence (`1..254`), reserving `0` and `PHASE_KILL` (`0xFF`) so neither state is used as a data phase.
- **Idle-Poll Memory Bus Throttling**: When inputs are not yet ready, the loop yields the hardware thread using target-specific sleep instructions (`nanosleep.u32 32;` on `__NVPTX__`, `s_sleep 1` on `__AMDGCN__`) to avoid saturating the VRAM memory controller with speculative polling reads.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/hw/evaluating_cell.hpp`](../../../include/slabflux/hw/evaluating_cell.hpp)
- **Namespace**: `slabflux::hw`
- **Verified Symbols & Invariants**:
  - `PHASE_KILL = 0xFF`: Sentinel phase tag for clean shutdown of the evaluation loop.
  - `GPU_CACHE_SECTOR_SIZE = 128`: Sector alignment constant.
  - `struct alignas(GPU_CACHE_SECTOR_SIZE) spatial_register`: 128-byte cell (`static_assert(sizeof(spatial_register) == GPU_CACHE_SECTOR_SIZE)`) containing `float payload_matrix[30]` (120 bytes), `uint32_t diagnostic_hash` (4 bytes), and `uint32_t phase_tag` (4 bytes).
  - `template <typename MathFunctor> class evaluating_cell`:
    - `continuous_evaluation_loop() noexcept`: Polls `input_a_->phase_tag` and `input_b_->phase_tag` with acquire semantics; exits if either equals `PHASE_KILL`. When both match `expected_phase_`, invokes `MathFunctor::compute(input_a_->payload_matrix, input_b_->payload_matrix, output_->payload_matrix)`, writes `diagnostic_hash = expected_phase_ ^ 0xCAFEBABE`, publishes `output_->phase_tag` with release semantics, and increments `expected_phase_` modulo 256 (skipping `0` and `PHASE_KILL`). Otherwise executes architecture-specific idle throttling.

## 3. References
1. **Kung, H. T.** (1982). *Why Systolic Architectures?* IEEE Computer.
2. **Dennis, J. B.** (1980). *Data Flow Supercomputers*. IEEE Computer.
3. **NVIDIA Corporation**. *PTX ISA Reference* (`nanosleep.u32`).
4. **AMD Corporation**. *AMD Instinct CDNA Architecture Reference Manual* (`s_sleep`).
