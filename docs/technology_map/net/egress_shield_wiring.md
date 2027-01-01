# SlabFlux Net: Egress Shield Wiring ([`slabflux/net/egress_shield_wiring.hpp`](../../../include/slabflux/net/egress_shield_wiring.hpp))

## 1. Architectural Overview

Performing scalar validation branches or blocking error handling between L3 cache and the NIC transmission backend stalls the egress loop and introduces tail-latency spikes, while failing to verify outbound envelopes risks transmitting corrupted or out-of-sequence frames. Within `slabflux::net`, `egress_shield_wiring` implements the Egress Integrity Shield Handoff at the final compute-to-NIC egress boundary, bridging an upstream lock-free `ConduitType` carrying `autotelic_chrysalis<T>` envelopes to a `nic_backend_` under the Teleological Agnosia failure model.

Designed for the single-consumer Egress thread, `egress_shield_wiring` extracts `autotelic_chrysalis<T>` envelopes wait-free from `compute_conduit_` on each `process_egress_tick()`, runs a 3-cycle AVX-512 BITALG indexical exhaustion check (`execute_silicon_shearing(expected_lsn_)`), and dispatches branchlessly through the 256-entry function-pointer matrix `aphasic_horizon_`. Only frames with `fray == 0` reach `nic_backend_->transmit(...)`; any non-zero `fray` is silently dropped (and optionally recorded to `security::semiotic_tapestry`) without stalling the transmission loop.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename ConduitType, typename T, typename EgressBackend> class egress_shield_wiring`
- **Private Nested Struct `struct alignas(64) egress_state`**:
  Cache-line isolated state for the Egress (consumer) thread:
  - `ConduitType* compute_conduit_` — Pointer to the upstream lock-free conduit.
  - `EgressBackend* nic_backend_` — Pointer to the NIC transmission backend supporting `transmit(const T&)`.
  - `const security::semiotic_tapestry* tapestry_{nullptr}` — Optional anomaly-recording tapestry (`engrave_anomaly(fray, expected_lsn_)`).
  - `uint32_t expected_lsn_{1}` — Expected Local Sequence Number, initialized to `1` and incremented on each popped envelope.
- **Private Type Alias & Dispatch Table**:
  - `using agnosia_sink_t = void (*)(egress_shield_wiring*, const T&, uint8_t);`
  - `agnosia_sink_t aphasic_horizon_[256]` — 256-entry Aphasic Horizon dispatch matrix indexed by `uint8_t fray`:
    - Index `0` -> `&execute_valid_transmission`
    - Indices `1..255` -> `&execute_void_transmission`
- **Private Static Helpers**:
  - `static void execute_valid_transmission(egress_shield_wiring* wiring, const T& payload, uint8_t) noexcept` — Calls `wiring->state_.nic_backend_->transmit(payload)`.
  - `static void execute_void_transmission(egress_shield_wiring* wiring, const T&, uint8_t fray) noexcept` — Drops transmission; if `wiring->state_.tapestry_` is non-null, calls `wiring->state_.tapestry_->engrave_anomaly(fray, wiring->state_.expected_lsn_)`.

## 3. Algorithms, Concurrency & Invariants
`process_egress_tick()` executes one non-blocking consumer tick:
1. **Wait-Free Extraction**: Calls `state_.compute_conduit_->try_pop(chrysalis_envelope)`. If empty, returns immediately without advancing `expected_lsn_`.
2. **Silicon Shearing (Indexical Exhaustion)**: Evaluates `uint8_t fray = chrysalis_envelope.execute_silicon_shearing(state_.expected_lsn_)` (3-cycle AVX-512 BITALG check).
3. **Teleological Agnosia Dispatch**: Calls `aphasic_horizon_[fray](this, chrysalis_envelope.raw_strand(), fray)`. Only `fray == 0` reaches `nic_backend_->transmit(...)`; any non-zero `fray` (`1..255`) routes to `execute_void_transmission`, starving the corrupted payload of transmission context and optionally engraving the anomaly into `tapestry_`.
4. **Sequence Advancement**: Increments `state_.expected_lsn_++`.

## 4. Public API & Signatures
- `explicit egress_shield_wiring(ConduitType& conduit, EgressBackend& backend)` — Binds `compute_conduit_` and `nic_backend_`, and populates `aphasic_horizon_[0..255]`.
- `void bind_tapestry(const security::semiotic_tapestry* tapestry) noexcept` — Attaches a `security::semiotic_tapestry` for anomaly engraving on frayed envelopes.
- `SLAB_FORCE_INLINE void process_egress_tick() noexcept` — Attempts a wait-free pop from `compute_conduit_`, validates via `execute_silicon_shearing`, dispatches via `aphasic_horizon_[fray]`, and advances `expected_lsn_`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
