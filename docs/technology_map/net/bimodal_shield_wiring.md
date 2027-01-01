# SlabFlux Net: Bimodal Shield Wiring ([`slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp))

## 1. Architectural Overview

Passing raw NIC or PCIe ingress buffers directly to a compute thread without hardware-level validation risks propagating corrupted DMA frames, whereas adding scalar validation branches, heap allocations, or shared-state locks between the I/O and compute threads introduces latency jitter and false sharing. In `slabflux::net`, `bimodal_shield_wiring` solves this at the I/O-to-compute ingress boundary by acting as the single-producer adapter that connects Tier 1 Symplectic Resonance Fencing (SRF, via `slabflux::compute::sovereign_signal<T>`) directly to Tier 2 Autologous Conflict Isomorphism (ACI, via `slabflux::net::autologous_isomorphism<T*>`) across a lock-free conduit.

Designed for the single-producer I/O ingress thread with producer state isolated to a 64-byte cache line, `bimodal_shield_wiring` performs zero-copy pointer transmutation of incoming PCIe/NIC buffers on each `on_raw_frame` call. It validates hardware-level integrity using 1-cycle AVX-512 VNNI fencing, frees invalid frames back to `Allocator`, wraps valid frame pointers into a clock-entangled ACI envelope (`++current_lsn_`), and pushes them wait-free into the downstream `ConduitType` feeding the compute thread.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename ConduitType, typename T, typename Allocator> class bimodal_shield_wiring`
- **Template Parameters**:
  - `ConduitType`: Lock-free conduit supporting `try_push(const autologous_isomorphism<T*>&)`.
  - `T`: Payload type wrapped by `sovereign_signal<T>`.
  - `Allocator`: Memory pool type supporting `free(T*)`.
- **Private Nested Struct `struct alignas(64) ingress_state`**:
  Cache-line isolated state for the I/O (producer) thread to prevent false sharing:
  - `ConduitType* compute_conduit_` — Pointer to the downstream compute conduit.
  - `Allocator* mem_pool_` — Pointer to the buffer allocator used to reclaim invalid frames.
  - `uint32_t current_lsn_{0}` — Monotonically incremented Local Sequence Number (LSN) used as the temporal `sequence_clock`.
- **Member Field**:
  - `ingress_state ingress_`

## 3. Algorithms, Concurrency & Invariants
`on_raw_frame(T* raw_network_buffer, int = 0)` executes the Tier 1 outer-perimeter ingress sequence:
1. **Zero-Copy Cast**: Reinterprets `raw_network_buffer` as `slabflux::compute::sovereign_signal<T>*`.
2. **Symplectic Resonance Fencing**: Calls `srf_signal->validate_and_vaporize()`. If validation fails (`[[unlikely]]`), frees `raw_network_buffer` via `ingress_.mem_pool_->free(raw_network_buffer)` and returns `true` so the caller (nexus) does not double-free.
3. **LSN Advancement**: Increments `ingress_.current_lsn_` and captures `active_lsn`.
4. **ACI Wrapping & Temporal Entanglement**: Constructs `slabflux::net::autologous_isomorphism<T*> aci_envelope(1, raw_network_buffer)` (Type `1`: valid data) and calls `aci_envelope.embed_symmetry(active_lsn)`.
5. **Wait-Free Conduit Push**: Pushes `aci_envelope` into `ingress_.compute_conduit_->try_push(aci_envelope)` and returns `true`.

## 4. Public API & Signatures
- `explicit bimodal_shield_wiring(ConduitType& conduit, Allocator& pool)` — Initializes `ingress_.compute_conduit_` and `ingress_.mem_pool_`.
- `SLAB_FORCE_INLINE bool on_raw_frame(T* raw_network_buffer, int /* res */ = 0) noexcept` — Validates the incoming raw frame via SRF, wraps the pointer in an ACI envelope entangled with `++current_lsn_`, and pushes it to the compute conduit; always returns `true`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/compute/sovereign_signal.hpp`](../../../include/slabflux/compute/sovereign_signal.hpp)
- [`slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
