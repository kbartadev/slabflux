# Blueprint: transport.hpp

**Headers:**
- [`include/slabflux/net/arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp)
- [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
- [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
- [`include/slabflux/net/backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)

## 1. Architectural Role
These four headers in `slabflux::net` provide lock-free L2 address resolution, SIMD-accelerated frame integrity envelopes, and predictive ingress load shedding. Together they protect the hot path from ARP lookup locks, silent memory/wire corruption, and downstream queue saturation.

## 2. Core Components & API Quick-Reference

### ARP Resolution (`arp_matrix.hpp`)
- **`struct alignas(64) arp_entry`**: Cache-line-sized (`static_assert(sizeof(arp_entry) == 64)`) seqlock-protected L2 entry containing `std::atomic<uint32_t> ip`, `uint8_t mac[6]`, `std::atomic<uint32_t> seqlock`, and `std::atomic<uint64_t> last_updated_ms`.
- **`template<size_t Capacity = 4096> class alignas(64) arp_matrix`**: Power-of-two capacity hash table using bounded linear probing (up to 8 slots):
  - `SLAB_HOT void insert(uint32_t ip, const uint8_t* mac, uint64_t now_ms) noexcept` — Ignores `ip == 0`; updates existing or empty slot under seqlock (`seq + 1` -> write -> `seq + 2`).
  - `SLAB_HOT bool resolve(uint32_t ip, uint8_t* out_mac) const noexcept` — Lock-free read loop using acquire loads and `_mm_pause()` when an odd seqlock indicates a concurrent write.

### Collision-Graph Envelope (`autologous_isomorphism.hpp`)
- **`template <typename T> class alignas(64) autologous_isomorphism`**: Requires `sizeof(T) <= 32` and `std::is_trivially_copyable_v<T>`. Stores `uint32_t type_id_` + `uint8_t payload_bytes_[28]` in a 256-bit `core_data_` lane alongside a 256-bit `echo_chamber_` lane.
  - `SLAB_FORCE_INLINE void embed_symmetry(uint32_t sequence_clock) noexcept` — Generates `echo_chamber_` via `_mm256_shuffle_epi32(data, _MM_SHUFFLE(0, 1, 2, 3))` XORed with `sequence_clock`.
  - `SLAB_FORCE_INLINE std::pair<uint32_t, T> extract_and_decouple(uint32_t sequence_clock) const noexcept` — Uses AVX-512 `_mm512_conflict_epi32` (`VPCONFLICTD`) and `_mm512_cmpeq_epi32_mask` to verify both the collision graph and clock-entangled data; branchlessly revokes `type_id` to `0` if `validity_mask != 0xFFFF`.

### BITALG Integrity Envelope (`autotelic_chrysalis.hpp`)
- **`template <typename T> class alignas(64) autotelic_chrysalis`**: Requires `sizeof(T) <= 64` and `std::is_trivially_copyable_v<T>`. Stores a 512-bit `somatic_payload_`/`somatic_vector_` and a 512-bit `ecdysian_anchor_`.
  - `SLAB_FORCE_INLINE static uint8_t fold_fray(__mmask64 mask) noexcept` — Folds a 64-bit mask into an 8-bit fray signature.
  - `SLAB_FORCE_INLINE void weave(uint64_t chronological_heartbeat) noexcept` — Expands `chronological_heartbeat` into `ecdysian_anchor_`, neutralizes baseline fray using `_mm512_bitshuffle_epi64_mask` (`VPSHUFBITQMB`), and XORs with the somatic vector.
  - `SLAB_FORCE_INLINE uint8_t execute_silicon_shearing(uint64_t expected_heartbeat) const noexcept` — Returns `0x00` if `ecdysian_anchor_` matches the expected anchor and `VPSHUFBITQMB` produces zero fray; non-zero otherwise.
  - `SLAB_FORCE_INLINE const T& raw_strand() const noexcept`

### Predictive Load Shedding (`backpressure_monitor.hpp`)
- **`template<typename IngressConduit, typename EgressConduit> class load_shedding_router`**:
  - `load_shedding_router(IngressConduit& in, const EgressConduit& out, size_t cap)`
  - `void route_incoming_packet(const void* raw_data)` — Samples `egress_.approx_size()` and `__rdtsc()`, updates a fixed-point Q16 EWMA occupancy velocity (`alpha = 0.25`), drops the packet (`dropped_frames_++`) if `egress_occupancy > (EgressCapacity * 7 / 10)` and `velocity_ewma_q16_ > (1 << 14)`, otherwise pushes via `ingress_.try_push(raw_data)`.

## 3. Integration & Constraints
- **ISA Requirements:** `autologous_isomorphism` requires AVX-512F + AVX-512CD (`_mm512_conflict_epi32`); `autotelic_chrysalis` requires AVX-512F + AVX-512BITALG (`_mm512_bitshuffle_epi64_mask`).
- **Cache-Line Alignment:** `arp_entry`, `arp_matrix`, `autologous_isomorphism`, and `autotelic_chrysalis` are all `alignas(64)` to prevent false sharing and enable aligned 512-bit loads/stores.
- **Thread Context:** `load_shedding_router::route_incoming_packet` is designed to be called from the network polling thread (not the downstream compute thread).
- **Related Files:**
  - Headers: [`arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp), [`autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp), [`autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp), [`backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)
  - Sibling & Foundation Docs: [`transport.md`](transport.md), [`foundation_transport.md`](foundation_transport.md), [`arp_matrix.md`](arp_matrix.md), [`autologous_isomorphism.md`](autologous_isomorphism.md), [`backpressure_monitor.md`](backpressure_monitor.md)
