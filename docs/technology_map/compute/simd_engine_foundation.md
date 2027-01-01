# Foundation: Branchless Engine ([`slabflux/compute/simd_engine.hpp`](../../../include/slabflux/compute/simd_engine.hpp))

## 1. Theoretical & Hardware Foundation
Deterministic low-latency execution requires eliminating unpredictable control-flow hazards, dynamic allocation, and exception unwinding on the hot path:

- **SIMD Data-Parallel Lookup & Zeroing**: Using 512-bit AVX-512 registers (`__m512i`), 8 contiguous 64-bit keys can be loaded and compared in a single vector instruction (`_mm512_cmpeq_epi64_mask`), producing an 8-bit predicate mask (`__mmask8`) without per-element branching. Combining this with hardware L1 prefetching (`_mm_prefetch` with `_MM_HINT_T0`) hides DRAM/L2 latency during linear scans. Deterministic 64-byte unaligned vector stores (`_mm512_storeu_si512`) zero memory segments without invoking `std::memset`.
- **Branchless Anomaly Routing (Aphasic Horizon)**: Instead of throwing exceptions or branching on error arbitration in the egress path, an 8-bit fray index selects a function pointer from a 256-entry dispatch table (`aphasic_horizon_[256]`). Index `0` routes to valid egress, while non-zero indices (`1..255`) route to a terminal no-op sink that optionally records anomalies via hardware telemetry.
- **Differential Divergence Traps & Drift Smoothing**: Comparing live SIMD state against a sorted schedule of known-good reference snapshots (`divergence_trap`) at specific Logical Sequence Numbers (LSNs) enables bit-identical or Mean Squared Error (MSE) drift verification. An Exponential Moving Average (EMA) over observed MSE allows the precision threshold to adapt dynamically to the noise floor.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/compute/simd_engine.hpp`](../../../include/slabflux/compute/simd_engine.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::compute::avx512_search_backend<T, Capacity>` (`alignas(4096)`, `static_assert(Capacity % 8 == 0)`):
    - `clear_segment(size_t start, size_t count)`: zeros `elements` in 64-byte chunks via `_mm512_setzero_si512` and `_mm512_storeu_si512`, with a scalar tail.
    - `on_event(const EventType* ev, uint64_t lsn)`: constrained via C++20 `requires` for `mesh::origin_reset_event` (clears the node's segment) vs. domain events.
    - `find_index_avx512(uint64_t target_key)`: scans 8 keys per iteration with `_mm_prefetch(..., _MM_HINT_T0)`, `_mm512_load_si512`, `_mm512_cmpeq_epi64_mask`, and `__builtin_ctz(mask)` (returns `-1` if not found).
  - `slabflux::compute::branchless_engine<StateLogic, EventType, EgressConduit>` (`alignas(64)`):
    - `config_bridge`: holds `std::atomic` fields `precision_delta`, `sanitizer_baseline`, `critical_drift`, `policy` (`drift_policy::BIT_IDENTICAL` / `drift_policy::MSE_BASED`), `weighted_sanitization`, and `drift_smoothing`.
    - `traps_[MAX_TRAPS]` (`MAX_TRAPS = 16`): LSN-sorted array of `divergence_trap` (`reference`, `lsn`), registered via `set_divergence_trap()`.
    - `aphasic_horizon_[256]`: function-pointer table of `agnosia_sink_t`; entry `0` is `execute_valid_egress` (`eg.try_push(val)`), entries `1..255` are `execute_void_egress` (calls `tapestry_->engrave_anomaly(fray, current_lsn_)` if bound).
    - `process(const EventType* event)` and `process_tick(const sys::tick_event* tick)`: increment `current_lsn_`, invoke `domain_state_`, run `numerical_sanitizer<value_type, StateLogic::capacity>::sanitize(...)`, switch `policy` to `drift_policy::MSE_BASED` if `_mm_popcnt_u64(mask) > (StateLogic::capacity / 20)`, run `monitor_emergency_drift()`, evaluate active `divergence_analyzer` traps, update `mse_ema_` (`alpha = 0.1f`) in `update_drift_smoothing()`, and update `state_hash_` via `_mm_crc32_u64`.
    - `on_control_plane_snapshot(...)`: updates `state_hash_` with `_mm_crc32_u64(state_hash_, 0x501AD540)` and triggers `snapshot_mgr_->async_snapshot(...)` if attached.
    - `process_warmup_ghost()`: executes a silent `domain_state_.on_event(&ghost_event, current_lsn_)` without advancing `current_lsn_` or `state_hash_`.

## 3. References
1. **Fog, Agner**. (2021). *Optimizing subroutines in assembly language: An optimization guide for x86 platforms*.
2. **Gough, C., & Steiner, W.** (2018). *AVX-512 Instruction Set Architecture*. Intel Press.
3. **Lamport, L.** (1977). *Proving the Correctness of Multiprocess Programs*. IEEE Transactions on Software Engineering.
