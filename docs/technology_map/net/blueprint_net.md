# Blueprint: Network Architecture General Overview

## 1. Architectural Role
The `slabflux::net` subsystem provides deterministic, zero-allocation networking primitives for L2 address resolution, cross-thread and wire integrity envelopes, and predictive ingress load shedding. Across its core headers—`arp_matrix.hpp`, `autologous_isomorphism.hpp`, `autotelic_chrysalis.hpp`, and `backpressure_monitor.hpp`—it eliminates heap allocations and OS locks on the hot path by combining cache-line-aligned seqlocks, AVX-512 hardware validation, and TSC-based queue velocity tracking.

## 2. Core Components & API Quick-Reference
- **`arp_matrix<Capacity = 4096>`** ([`arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp)):
  - Lock-free, zero-allocation L2 ARP table backed by `alignas(64) arp_entry` slots (`sizeof(arp_entry) == 64`, seqlock-protected).
  - `insert(uint32_t ip, const uint8_t* mac, uint64_t now_ms)` and `resolve(uint32_t ip, uint8_t* out_mac)` with bounded linear probing (8 slots).
- **`autologous_isomorphism<T>`** ([`autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)):
  - `alignas(64)` 512-bit ACI integrity envelope (`sizeof(T) <= 32`, `std::is_trivially_copyable_v<T>`).
  - `embed_symmetry(uint32_t sequence_clock)` and `extract_and_decouple(uint32_t sequence_clock)` using AVX-512 `VPCONFLICTD` (`_mm512_conflict_epi32`) and branchless `type_id` revocation to `0`.
- **`autotelic_chrysalis<T>`** ([`autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)):
  - `alignas(64)` 1024-bit egress integrity envelope (`sizeof(T) <= 64`, `std::is_trivially_copyable_v<T>`).
  - `weave(uint64_t chronological_heartbeat)` and `execute_silicon_shearing(uint64_t expected_heartbeat)` returning an 8-bit fray mask (`0x00` = intact) via AVX-512 BITALG (`_mm512_bitshuffle_epi64_mask`).
- **`load_shedding_router<IngressConduit, EgressConduit>`** ([`backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)):
  - Predictive load-shedding router tracking egress queue occupancy velocity via `__rdtsc()` and a Q16 EWMA (`velocity_ewma_q16_`).
  - `route_incoming_packet(const void* raw_data)` drops packets when `egress_occupancy > (EgressCapacity * 7 / 10)` and `velocity_ewma_q16_ > (1 << 14)` before attempting `ingress_.try_push(raw_data)`.

## 3. Integration & Constraints
- **Alignment & Sizing**: `arp_matrix<Capacity>` requires power-of-two `Capacity`; `arp_entry`, `autologous_isomorphism`, and `autotelic_chrysalis` are `alignas(64)`.
- **ISA Requirements**: `autologous_isomorphism` requires AVX-512F/CD and AVX2; `autotelic_chrysalis` requires AVX-512F and AVX-512 BITALG; `load_shedding_router` uses `__rdtsc()`.
- **Headers**:
  - [`include/slabflux/net/arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp)
  - [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
  - [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
  - [`include/slabflux/net/backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)
- **Sibling Docs**: [net.md](net.md), [net.index.md](net.index.md), [foundation_net.md](foundation_net.md)
