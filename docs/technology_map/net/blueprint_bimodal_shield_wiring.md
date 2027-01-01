# Blueprint: bimodal_shield_wiring.hpp

**Header:** [`include/slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp)

## 1. Architectural Role
`bimodal_shield_wiring` bridges the I/O ingress perimeter and the compute conduit in `slabflux::net`. Executed on the I/O producer thread, it validates incoming raw network buffers using `slabflux::compute::sovereign_signal<T>`, wraps valid buffer pointers in an `autologous_isomorphism<T*>` ACI envelope entangled with a monotonically increasing local sequence number (`current_lsn_`), and pushes the envelope wait-free into the downstream `ConduitType`.

## 2. Core Components & API Quick-Reference
- **Class**: `template <typename ConduitType, typename T, typename Allocator> class bimodal_shield_wiring` (`namespace slabflux::net`)
  - **Internal State**:
    - `struct alignas(64) ingress_state` (`ingress_`):
      - `ConduitType* compute_conduit_`
      - `Allocator* mem_pool_`
      - `uint32_t current_lsn_{0}`
  - **Constructor**:
    - `explicit bimodal_shield_wiring(ConduitType& conduit, Allocator& pool)` — binds the target compute conduit and memory pool.
  - **Methods**:
    - `SLAB_FORCE_INLINE bool on_raw_frame(T* raw_network_buffer, int /* res */ = 0) noexcept`:
      1. Reinterprets `raw_network_buffer` as `slabflux::compute::sovereign_signal<T>*`.
      2. Calls `srf_signal->validate_and_vaporize()`. If invalid (`[[unlikely]]`), frees `raw_network_buffer` via `ingress_.mem_pool_->free(raw_network_buffer)` and returns `true` (so the caller does not double-free).
      3. Increments `ingress_.current_lsn_` to obtain `active_lsn`.
      4. Constructs `slabflux::net::autologous_isomorphism<T*> aci_envelope(1, raw_network_buffer)` (type ID `1`).
      5. Calls `aci_envelope.embed_symmetry(active_lsn)`.
      6. Pushes `aci_envelope` via `ingress_.compute_conduit_->try_push(aci_envelope)` and returns `true`.

## 3. Integration & Constraints
- **Threading**: `on_raw_frame` is designed for exclusive execution by the single I/O ingress producer thread; `ingress_state` is `alignas(64)` to isolate producer state on its own cache line.
- **Type Requirements**:
  - `T*` must satisfy `autologous_isomorphism<T*>` constraints (`sizeof(T*) <= 32`, trivially copyable).
  - `Allocator` must provide `free(T*)`.
  - `ConduitType` must provide `try_push(const autologous_isomorphism<T*>&)`.
- **Sequence Synchronization**: `current_lsn_` starts at `0` and pre-increments, so the first valid frame receives `active_lsn == 1`. Downstream consumers calling `extract_and_decouple` must advance their expected clock in lockstep.
- **Header**: [`include/slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp)
- **Sibling Docs**: [bimodal_shield_wiring.md](bimodal_shield_wiring.md), [foundation_bimodal_shield_wiring.md](foundation_bimodal_shield_wiring.md), [blueprint_autologous_isomorphism.md](blueprint_autologous_isomorphism.md), [blueprint_egress_shield_wiring.md](blueprint_egress_shield_wiring.md)
