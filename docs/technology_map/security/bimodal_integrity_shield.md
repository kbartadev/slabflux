# Foundation: Bimodal Integrity Shield (`slabflux/security/bimodal_integrity_shield.hpp`)

> **Header status:** No `slabflux/security/bimodal_integrity_shield.hpp` header is currently present in `include/`; see [`slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp) and [`slabflux/core/integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp).

## 1. Architectural Overview
Namespace: `slabflux::net` (in [`slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp))

Running multiple independent integrity checks—such as wire-level frame validation and inter-thread envelope verification—sequentially on a single thread doubles hot-path CPU cycle latency, while omitting either check leaves the I/O ingress path exposed to malformed PCIe/NIC frames or the lock-free compute conduit exposed to torn or out-of-sequence handoffs. `bimodal_shield_wiring` solves this by deploying two orthogonal hardware integrity mechanisms asymmetrically across the thread topology as the ingress-to-compute handoff adapter:
- **Tier 1 (Outer Perimeter — I/O Ingress Thread):** Deploys Symplectic Resonance Fencing (`slabflux::compute::sovereign_signal<T>`) directly on incoming raw PCIe/NIC frames. Protects against wire/bus corruption via 1-cycle AVX-512 VNNI validation (`validate_and_vaporize()`), immediately dropping and freeing invalid frames.
- **Tier 2 (Inner Core — Shared-Memory Conduit to Compute Thread):** Wraps valid frame pointers in an Autologous Conflict Isomorphism (ACI) envelope (`slabflux::net::autologous_isomorphism<T*>`) entangled with a monotonically incremented `current_lsn_` before pushing into `compute_conduit_`. The compute thread subsequently validates the ACI envelope against the expected sequence clock.

By separating SRF validation (I/O thread) and ACI validation (Compute thread) across cache-isolated CPU cores, the two validations overlap in execution time without stacking their latency on the same core.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename ConduitType, typename T, typename Allocator> class bimodal_shield_wiring`
- **Private Cache-Line Isolated State (`struct alignas(64) ingress_state`):**
  - `ConduitType* compute_conduit_` — Pointer to the lock-free conduit feeding the compute thread.
  - `Allocator* mem_pool_` — Pointer to the buffer allocator/pool used to free dropped frames.
  - `uint32_t current_lsn_{0}` — Monotonic local sequence number used as the temporal clock for ACI entanglement.
- **Instance Member:**
  - `ingress_state ingress_` — Cache-line aligned (`alignas(64)`) state dedicated to the I/O producer thread.

## 3. Algorithms, Concurrency & Invariants
`on_raw_frame(T* raw_network_buffer, int /* res */ = 0) noexcept` executes on the I/O ingress thread:
1. **SRF Cast & Validation:** Reinterprets `raw_network_buffer` as `slabflux::compute::sovereign_signal<T>*` and calls `srf_signal->validate_and_vaporize()`.
2. **Drop on Failure (`[[unlikely]]`):** If validation fails, returns `raw_network_buffer` to the pool via `ingress_.mem_pool_->free(raw_network_buffer)` and returns `true` (signaling the nexus that the frame was handled and must not be double-freed).
3. **LSN Advance:** Increments `uint32_t active_lsn = ++ingress_.current_lsn_`.
4. **ACI Wrapping & Entanglement:** Constructs `slabflux::net::autologous_isomorphism<T*> aci_envelope(1, raw_network_buffer)` (`type_id = 1` for valid data) and calls `aci_envelope.embed_symmetry(active_lsn)`.
5. **Wait-Free Handoff:** Pushes `aci_envelope` into `ingress_.compute_conduit_->try_push(aci_envelope)` and returns `true`.

## 4. Public API & Signatures

### `template <typename ConduitType, typename T, typename Allocator> class bimodal_shield_wiring`
- `explicit bimodal_shield_wiring(ConduitType& conduit, Allocator& pool)` — Initializes `ingress_.compute_conduit_` and `ingress_.mem_pool_`.
- `SLAB_FORCE_INLINE bool on_raw_frame(T* raw_network_buffer, int /* res */ = 0) noexcept` — Executes Tier 1 SRF validation, wraps valid pointers in an LSN-entangled ACI envelope, and pushes to the compute conduit.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/compute/sovereign_signal.hpp`](../../../include/slabflux/compute/sovereign_signal.hpp)
- [`slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
