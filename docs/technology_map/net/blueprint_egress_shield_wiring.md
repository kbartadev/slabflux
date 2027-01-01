# Blueprint: egress_shield_wiring.hpp

**Header:** [`include/slabflux/net/egress_shield_wiring.hpp`](../../../include/slabflux/net/egress_shield_wiring.hpp)

## 1. Architectural Role
`egress_shield_wiring` is the outbound integrity gate between a compute-to-egress conduit and the NIC backend in `slabflux::net`. Executed on the egress consumer thread, it pops `autotelic_chrysalis<T>` envelopes from `ConduitType`, validates them via AVX-512 BITALG `execute_silicon_shearing`, and routes execution through a 256-entry `aphasic_horizon_` function-pointer table: index `0` transmits the payload, while indices `1..255` suppress transmission and optionally engrave the anomaly into a `security::semiotic_tapestry`.

## 2. Core Components & API Quick-Reference
- **Class**: `template <typename ConduitType, typename T, typename EgressBackend> class egress_shield_wiring` (`namespace slabflux::net`)
  - **Internal State**:
    - `struct alignas(64) egress_state` (`state_`):
      - `ConduitType* compute_conduit_`
      - `EgressBackend* nic_backend_`
      - `const security::semiotic_tapestry* tapestry_{nullptr}`
      - `uint32_t expected_lsn_{1}`
    - `agnosia_sink_t aphasic_horizon_[256]` (`void (*)(egress_shield_wiring*, const T&, uint8_t)`):
      - `[0]` -> `execute_valid_transmission`: calls `state_.nic_backend_->transmit(payload)`.
      - `[1..255]` -> `execute_void_transmission`: if `state_.tapestry_` is bound, calls `state_.tapestry_->engrave_anomaly(fray, state_.expected_lsn_)`; does not transmit.
  - **Constructor & Methods**:
    - `explicit egress_shield_wiring(ConduitType& conduit, EgressBackend& backend)` — initializes conduit/backend pointers and populates `aphasic_horizon_`.
    - `void bind_tapestry(const security::semiotic_tapestry* tapestry) noexcept` — attaches an optional anomaly tapestry.
    - `SLAB_FORCE_INLINE void process_egress_tick() noexcept`:
      1. Calls `state_.compute_conduit_->try_pop(chrysalis_envelope)`.
      2. If popped, computes `uint8_t fray = chrysalis_envelope.execute_silicon_shearing(state_.expected_lsn_)`.
      3. Invokes `aphasic_horizon_[fray](this, chrysalis_envelope.raw_strand(), fray)`.
      4. Increments `state_.expected_lsn_`.

## 3. Integration & Constraints
- **Threading**: `process_egress_tick()` is designed for a single egress consumer thread; `egress_state` is `alignas(64)`.
- **Sequence Alignment**: `expected_lsn_` starts at `1` and increments on every popped `autotelic_chrysalis<T>` envelope. The producer weaving envelopes with `weave(chronological_heartbeat)` must match this sequence.
- **Type Requirements**:
  - `T` must satisfy `autotelic_chrysalis<T>` (`sizeof(T) <= 64`, `std::is_trivially_copyable_v<T>`).
  - `ConduitType` must provide `try_pop(autotelic_chrysalis<T>&)`.
  - `EgressBackend` must provide `transmit(const T&)`.
- **Header**: [`include/slabflux/net/egress_shield_wiring.hpp`](../../../include/slabflux/net/egress_shield_wiring.hpp)
- **Sibling Docs**: [egress_shield_wiring.md](egress_shield_wiring.md), [foundation_egress_shield_wiring.md](foundation_egress_shield_wiring.md), [blueprint_bimodal_shield_wiring.md](blueprint_bimodal_shield_wiring.md)
