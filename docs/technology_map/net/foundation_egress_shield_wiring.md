# Foundation: egress_shield_wiring.hpp

**Header:** [`include/slabflux/net/egress_shield_wiring.hpp`](../../../include/slabflux/net/egress_shield_wiring.hpp)

## 1. Theoretical & Hardware Foundation

`egress_shield_wiring` guards the final hop from the compute conduit to the NIC backend by combining `autotelic_chrysalis` verification with a branchless 256-entry dispatch table (`aphasic_horizon_`).

1. **BITALG Silicon Shearing**: On each `process_egress_tick()`, the consumer pops an `autotelic_chrysalis<T>` envelope via `compute_conduit_->try_pop(chrysalis_envelope)` and computes an 8-bit fray signature via `execute_silicon_shearing(state_.expected_lsn_)` (backed by AVX-512 BITALG `VPSHUFBITQMB` / `_mm512_bitshuffle_epi64_mask`).
2. **Branchless Failure Isolation (Aphasic Horizon)**: Rather than branching on the fray result, `egress_shield_wiring` indexes directly into `aphasic_horizon_[fray]` (`agnosia_sink_t[256]`). Entry `0` points to `execute_valid_transmission` (which calls `nic_backend_->transmit(payload)`), while entries `1..255` point to `execute_void_transmission` (which withholds transmission and records the anomaly via `tapestry_->engrave_anomaly(fray, expected_lsn_)` if a `semiotic_tapestry` is bound).
3. **Cache-Line Isolation**: Consumer state (`compute_conduit_`, `nic_backend_`, `tapestry_`, `expected_lsn_`) is aligned to 64 bytes (`struct alignas(64) egress_state`).

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/net/egress_shield_wiring.hpp`](../../../include/slabflux/net/egress_shield_wiring.hpp)
  - [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
- **Primary Class:** `slabflux::net::egress_shield_wiring<ConduitType, T, EgressBackend>`
- **Key Members & Methods:**
  - `egress_state` (`alignas(64)`): Holds `compute_conduit_`, `nic_backend_`, `tapestry_`, and `expected_lsn_{1}`.
  - `aphasic_horizon_[256]`: Function-pointer table mapping `0` to `execute_valid_transmission` and `1..255` to `execute_void_transmission`.
  - `bind_tapestry(const security::semiotic_tapestry* tapestry)`: Attaches the anomaly-recording tapestry.
  - `process_egress_tick()`: Pops from `compute_conduit_`, runs `execute_silicon_shearing`, dispatches through `aphasic_horizon_[fray]`, and increments `expected_lsn_`.

## 3. References

1. **Intel Corporation**. *Intel Advanced Vector Extensions Programming Reference*. (BITALG instructions, `VPSHUFBITQMB` latency bounds).
