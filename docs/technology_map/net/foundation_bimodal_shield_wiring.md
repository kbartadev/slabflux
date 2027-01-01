# Foundation: bimodal_shield_wiring.hpp

**Header:** [`include/slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp)

## 1. Theoretical & Hardware Foundation

`bimodal_shield_wiring` bridges the I/O ingress thread and the compute thread across a lock-free conduit without cross-thread cache contention or scalar validation overhead on the hot path.

1. **Two-Tier Integrity Handoff**: Incoming raw network buffers are first checked at the outer perimeter via Symplectic Resonance Fencing (`slabflux::compute::sovereign_signal<T>::validate_and_vaporize()`). Invalid frames (`[[unlikely]]`) are immediately returned to `mem_pool_` via `free(raw_network_buffer)` and reported as handled (`return true`) so the caller does not double-free.
2. **Sequence-Entangled Transport**: Validated buffer pointers (`T*`) are incremented against a producer-local sequence counter (`current_lsn_`), wrapped in `slabflux::net::autologous_isomorphism<T*>(1, raw_network_buffer)`, entangled via `embed_symmetry(active_lsn)`, and pushed wait-free into `compute_conduit_->try_push(aci_envelope)`.
3. **Cache-Line Isolation**: Producer-side state (`compute_conduit_`, `mem_pool_`, `current_lsn_`) is grouped into `struct alignas(64) ingress_state` to prevent false sharing with adjacent structures.

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp)
  - [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
- **Primary Class:** `slabflux::net::bimodal_shield_wiring<ConduitType, T, Allocator>`
- **Key Members & Methods:**
  - `ingress_state` (`alignas(64)`): Holds `ConduitType* compute_conduit_`, `Allocator* mem_pool_`, and `uint32_t current_lsn_{0}`.
  - `on_raw_frame(T* raw_network_buffer, int = 0) noexcept`: Executes `srf_signal->validate_and_vaporize()`, constructs `autologous_isomorphism<T*>(1, raw_network_buffer)`, calls `embed_symmetry(active_lsn)`, and pushes to `compute_conduit_->try_push(aci_envelope)`.

## 3. References

1. **Intel Corporation**. *Intel AVX-512 VNNI Instructions Reference*. (Dot-product matrix convolution bounds).
2. **Mellor-Crummey, J. M.** (1991). *Concurrent Queue Operations*. (Lock-free memory boundary verification theory).
