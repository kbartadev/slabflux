# Blueprint: Retransmission Buffer & NACK Handler

## 1. Architectural Role
This blueprint covers the core `slabflux::net` integrity, address-resolution, and backpressure primitives defined in `arp_matrix.hpp`, `autologous_isomorphism.hpp`, `autotelic_chrysalis.hpp`, and `backpressure_monitor.hpp`. Together they provide lock-free L2 ARP lookup, AVX-512 ingress/egress payload integrity envelopes, and predictive ingress load shedding to protect downstream conduits and retransmission/NACK pipelines from overload and memory corruption.

## 2. Core Components & API Quick-Reference
- **`arp_matrix<Capacity = 4096>`** ([`arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp)):
  - `struct alignas(64) arp_entry` — 64-byte seqlock-protected L2 entry (`ip`, `mac[6]`, `seqlock`, `last_updated_ms`).
  - `insert(uint32_t ip, const uint8_t* mac, uint64_t now_ms)` and `resolve(uint32_t ip, uint8_t* out_mac)` with 8-slot bounded linear probing.
- **`autologous_isomorphism<T>`** ([`autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)):
  - `alignas(64)` 512-bit ACI envelope (`sizeof(T) <= 32`, `std::is_trivially_copyable_v<T>`).
  - `embed_symmetry(uint32_t sequence_clock)` and `extract_and_decouple(uint32_t sequence_clock)` using AVX-512 `VPCONFLICTD` (`_mm512_conflict_epi32`) and branchless `type_id` revocation to `0`.
- **`autotelic_chrysalis<T>`** ([`autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)):
  - `alignas(64)` 1024-bit egress envelope (`sizeof(T) <= 64`, `std::is_trivially_copyable_v<T>`).
  - `weave(uint64_t chronological_heartbeat)` and `execute_silicon_shearing(uint64_t expected_heartbeat)` returning an 8-bit fray signature (`0x00` = intact) via AVX-512 BITALG (`_mm512_bitshuffle_epi64_mask`).
- **`load_shedding_router<IngressConduit, EgressConduit>`** ([`backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)):
  - `load_shedding_router(IngressConduit& in, const EgressConduit& out, size_t cap)`
  - `route_incoming_packet(const void* raw_data)` — tracks `__rdtsc()`-based egress occupancy derivative via `velocity_ewma_q16_`; drops packets if `egress_occupancy > (EgressCapacity * 7 / 10)` and `velocity_ewma_q16_ > (1 << 14)` before forwarding via `ingress_.try_push(raw_data)`.

## 3. Integration & Constraints
- **Alignment & Sizing**: `arp_matrix<Capacity>` requires power-of-two `Capacity`; `arp_entry` is `static_assert`ed to 64 bytes; `autologous_isomorphism` and `autotelic_chrysalis` are `alignas(64)`.
- **Hardware Requirements**: AVX-512F/CD + AVX2 (`autologous_isomorphism`), AVX-512F + AVX-512 BITALG (`autotelic_chrysalis`), and `__rdtsc()` (`load_shedding_router`).
- **Headers**:
  - [`include/slabflux/net/arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp)
  - [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
  - [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
  - [`include/slabflux/net/backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)
- **Sibling Docs**: [retransmission_nack.md](retransmission_nack.md), [foundation_retransmission_nack.md](foundation_retransmission_nack.md), [blueprint_retransmission_buffer.md](blueprint_retransmission_buffer.md), [blueprint_nack_handler.md](blueprint_nack_handler.md)
