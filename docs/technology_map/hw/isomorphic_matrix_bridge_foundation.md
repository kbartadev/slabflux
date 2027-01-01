# Foundation: Isomorphic Matrix Bridge ([`slabflux/hw/isomorphic_matrix_bridge.hpp`](../../../include/slabflux/hw/isomorphic_matrix_bridge.hpp))

## 1. Theoretical & Hardware Foundation
Standard heterogeneous compute runtimes (such as CUDA, Vulkan, or HIP) introduce OS kernel transitions and software command-queue overhead. `isomorphic_matrix_bridge` models CPU-to-GPU dispatch and completion as lock-free, cache-line-aligned shared memory state transitions over mapped PCIe memory:

- **Non-Temporal Write-Combining Streaming**: On x86-64 with AVX-512, `_mm512_stream_si512` issues a 64-byte non-temporal store that bypasses the CPU L1/L2 cache hierarchy and writes through the Write-Combining Buffers (WCB). This prevents GPU command descriptors from evicting hot host state and aligns each slot to a single 64-byte cache line / PCIe Transaction Layer Packet (TLP) boundary.
- **Store Serialization**: `_mm_sfence()` drains the Write-Combining Buffers and orders prior non-temporal stores before subsequent emissions, ensuring the full 64-byte `emission_slot` (including its `phase_tag`) becomes visible in order.
- **Monotonic Phase-Tag Synchronization**: Rather than atomic Read-Modify-Write (RMW) CAS loops—which trigger Read-For-Ownership (RFO) cache-line bouncing—each lane uses an 8-bit wrap-around `phase_tag` (`1..255`, reserving `0` as the uninitialized/vacuum state).
- **TSO Acquire Polling**: On x86-64 Total Store Order (TSO), `__atomic_load_n(..., __ATOMIC_ACQUIRE)` compiles to a plain load with compiler reordering constraints, paired with `_mm_lfence()` after a phase match before reading the payload (`result_ptr`).

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/hw/isomorphic_matrix_bridge.hpp`](../../../include/slabflux/hw/isomorphic_matrix_bridge.hpp)
- **Namespace**: `slabflux::gpu`
- **Verified Symbols & Invariants**:
  - `MATRIX_LANES = 128`: Power-of-two lane count verified via `static_assert(std::has_single_bit(MATRIX_LANES))` for O(1) bitmask indexing (`(current_lane_ + 1) & (MATRIX_LANES - 1)`).
  - `struct alignas(CACHE_LINE_SIZE) emission_slot`: 64-byte (`static_assert(sizeof(emission_slot) == 64)`) CPU-to-GPU descriptor containing `tensor_a_ptr`, `tensor_b_ptr`, `result_ptr`, `dimension_x`, `dimension_y`, `operation_code`, `reserved_padding[3]`, and `phase_tag`.
  - `struct alignas(CACHE_LINE_SIZE) response_slot`: 64-byte (`static_assert(sizeof(response_slot) == 64)`) GPU-to-CPU completion descriptor containing `result_ptr`, `integrity_hash`, `reserved_padding[5]`, and `phase_tag`.
  - `class isomorphic_matrix_bridge`:
    - `stream_evaluation_state(...) noexcept`: Constructs an `alignas(CACHE_LINE_SIZE) emission_slot` on the stack, advances `current_lane_` and wraps `current_phase_` (skipping `0`), loads via `_mm512_load_si512`, streams to `emission_plane_[target_lane]` via `_mm512_stream_si512`, and serializes via `_mm_sfence()`.
  - `template <typename IngressConduit> class gpu_ingress_poller`:
    - `poll_sweep() noexcept`: Unrolled (`#pragma GCC unroll 8`) sweep across `MATRIX_LANES`, reading `response_plane_[lane].phase_tag` with `__atomic_load_n(..., __ATOMIC_ACQUIRE)` (or `volatile` + `std::atomic_thread_fence(std::memory_order_acquire)` on non-GCC/Clang). On match with `expected_phase_[lane]`, executes `_mm_lfence()`, forwards `result_ptr` to `deterministic_conduit_->try_push(...)`, and advances `expected_phase_[lane]` (skipping `0`).

## 3. References
1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*.
2. **PCI-SIG**. *PCI Express Base Specification*.
3. **Lamport, L.** (1977). *Proving the Correctness of Multiprocess Programs*. IEEE Transactions on Software Engineering.
4. **Drepper, U.** (2007). *What Every Programmer Should Know About Memory*. Red Hat, Inc.
