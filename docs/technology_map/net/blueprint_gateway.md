# Blueprint: gateway.hpp

## 1. Architectural Role
No `gateway.hpp` header exists in `include/slabflux/net/`. Across the `net` subsystem, the core gateway and perimeter responsibilities—L2 address resolution, ingress/egress memory integrity envelopes, and predictive ingress load shedding—are implemented across four foundational headers: `arp_matrix.hpp`, `autologous_isomorphism.hpp`, `autotelic_chrysalis.hpp`, and `backpressure_monitor.hpp`.

## 2. Core Components & API Quick-Reference
- **`arp_matrix<Capacity = 4096>`** ([`arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp)):
  - `struct alignas(64) arp_entry` (64-byte seqlock-protected IPv4-to-MAC entry: `std::atomic<uint32_t> ip`, `uint8_t mac[6]`, `std::atomic<uint32_t> seqlock`, `std::atomic<uint64_t> last_updated_ms`).
  - `SLAB_HOT void insert(uint32_t ip, const uint8_t* mac, uint64_t now_ms) noexcept` and `SLAB_HOT bool resolve(uint32_t ip, uint8_t* out_mac) const noexcept` using `ip & (Capacity - 1)` with bounded linear probing (up to 8 slots).
- **`autologous_isomorphism<T>`** ([`autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)):
  - `alignas(64)` 512-bit ACI envelope (`sizeof(T) <= 32`, `std::is_trivially_copyable_v<T>`).
  - `embed_symmetry(uint32_t sequence_clock)` and `extract_and_decouple(uint32_t sequence_clock)` using AVX-512 `VPCONFLICTD` (`_mm512_conflict_epi32`) and branchless type-ID revocation (`0` on failure).
- **`autotelic_chrysalis<T>`** ([`autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)):
  - `alignas(64)` 1024-bit egress envelope (`sizeof(T) <= 64`, `std::is_trivially_copyable_v<T>`).
  - `weave(uint64_t chronological_heartbeat)` and `execute_silicon_shearing(uint64_t expected_heartbeat)` returning an 8-bit fray signature (`0x00` = intact) via AVX-512 BITALG (`_mm512_bitshuffle_epi64_mask`).
- **`load_shedding_router<IngressConduit, EgressConduit>`** ([`backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)):
  - Constructor: `load_shedding_router(IngressConduit& in, const EgressConduit& out, size_t cap)`.
  - `void route_incoming_packet(const void* raw_data)` — tracks `__rdtsc()`-based egress occupancy derivative via Q16 EWMA (`velocity_ewma_q16_`), shedding packets if `egress_occupancy > (EgressCapacity * 7 / 10)` and `velocity_ewma_q16_ > (1 << 14)` before calling `ingress_.try_push(raw_data)`.

## 3. Integration & Constraints
- **Power-of-Two Sizing**: `arp_matrix<Capacity>` enforces `(Capacity & (Capacity - 1)) == 0`.
- **Cache-Line & SIMD Requirements**: `arp_entry` is `static_assert`ed to `64` bytes; `autologous_isomorphism` requires AVX-512F/CD + AVX2; `autotelic_chrysalis` requires AVX-512F + AVX-512 BITALG (`_mm512_bitshuffle_epi64_mask`).
- **Headers**:
  - [`include/slabflux/net/arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp)
  - [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
  - [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
  - [`include/slabflux/net/backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)
- **Sibling Docs**: [gateway.md](gateway.md), [foundation_gateway.md](foundation_gateway.md), [blueprint_demux_gateway.md](blueprint_demux_gateway.md)
