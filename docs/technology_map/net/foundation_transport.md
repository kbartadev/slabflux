# Foundation: transport.hpp

## 1. Theoretical & Hardware Foundation
- **Cache-Line Geometry & Seqlock Concurrency:** Aligning per-entry structures to 64 bytes (`alignas(64)`) prevents false sharing across cores. A sequence lock (`seqlock`) enables lock-free, zero-allocation L2 ARP resolution: writers increment an odd/even sequence counter with `memory_order_release`, and readers retry with `_mm_pause()` only when an odd sequence or mismatch is observed under `memory_order_acquire`.
- **AVX-512CD Collision-Graph Integrity (`VPCONFLICTD`):** `autologous_isomorphism` pairs a 256-bit core vector with a 256-bit clock-modified permutation (`_mm256_shuffle_epi32` + `_mm256_xor_si256`) inside a 512-bit cache-aligned envelope. On extraction, `_mm512_conflict_epi32` computes the 32-bit lane conflict graph and compares both the graph and vector contents against the expected clock-entangled state, branchlessly zeroing `type_id_` on mismatch.
- **AVX-512 BITALG Bit-Shuffling Integrity (`VPSHUFBITQMB`):** `autotelic_chrysalis` pairs a 512-bit payload (`somatic_vector_`) with a 512-bit sequence map (`ecdysian_anchor_`). Using `_mm512_bitshuffle_epi64_mask` and `_mm512_cmpneq_epi64_mask`, `execute_silicon_shearing` folds any anchor mismatch or bit-shear fault into an 8-bit fray signature (`0x00` indicates integrity).
- **Predictive Q16 Fixed-Point Load Shedding:** Instead of relying solely on static high-water marks, `load_shedding_router` computes the time derivative of egress queue occupancy in Q16 fixed-point using `__rdtsc()` and smooths it with an integer IIR EWMA ($\alpha = 0.25$) to drop packets preemptively before downstream saturation.

## 2. Grounding in Codebase
- **Headers:**
  - [`include/slabflux/net/arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp)
  - [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
  - [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
  - [`include/slabflux/net/backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::net::arp_entry` (`alignas(64)`, `static_assert(sizeof(arp_entry) == 64)`): Seqlock-protected IPv4-to-MAC entry (`ip`, `mac[6]`, `seqlock`, `last_updated_ms`).
  - `template<size_t Capacity = 4096> class alignas(64) slabflux::net::arp_matrix`: Power-of-two `Capacity`; `insert` and `resolve` use bounded linear probing (8 slots) from `ip & (Capacity - 1)`.
  - `template <typename T> class alignas(64) slabflux::net::autologous_isomorphism`: Requires `sizeof(T) <= 32` and `std::is_trivially_copyable_v<T>`. Provides `embed_symmetry(uint32_t sequence_clock)` and `extract_and_decouple(uint32_t sequence_clock)` returning `{extracted_type, output}` with `extracted_type == 0` on integrity failure.
  - `template <typename T> class alignas(64) slabflux::net::autotelic_chrysalis`: Requires `sizeof(T) <= 64` and `std::is_trivially_copyable_v<T>`. Provides `weave(uint64_t chronological_heartbeat)`, `execute_silicon_shearing(uint64_t expected_heartbeat)`, `fold_fray(__mmask64)`, and `raw_strand()`.
  - `template<typename IngressConduit, typename EgressConduit> class slabflux::net::load_shedding_router`: `route_incoming_packet(const void* raw_data)` drops frames when `egress_occupancy > (EgressCapacity * 7 / 10) && velocity_ewma_q16_ > (1 << 14)`, otherwise forwards via `ingress_.try_push(raw_data)`.

## 3. References
1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*. (Guidelines on cache line sizes, False Sharing, and alignment).
2. **Mellor-Crummey, J. M., & Scott, M. L.** (1991). *Synchronization Without Contention*. ASPLOS. (False sharing eradication principles).
