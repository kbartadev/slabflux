# Foundation: Autologous Isomorphism ([`slabflux/security/autologous_isomorphism.hpp`](../../../include/slabflux/security/autologous_isomorphism.hpp))

## 1. Theoretical & Hardware Foundation
Passing trivially copyable payloads across shared-memory or lock-free conduits exposes systems to tearing, stale reads, and silent memory corruption. Rather than throwing exceptions or maintaining reference-counted wrappers, `autologous_isomorphism<T>` pairs a 256-bit payload envelope (`type_id_` + up to 28 payload bytes) with a 256-bit temporal reflection vector (`echo_chamber_`) inside a single 64-byte cache-line-aligned 512-bit structure.

- **Temporal Permutation & Reflection:** On emission (`embed_symmetry`), the 256-bit core vector is permuted across 32-bit lanes (`_mm256_shuffle_epi32` with `_MM_SHUFFLE(0, 1, 2, 3)`) and XORed with the broadcast `sequence_clock` (`_mm256_set1_epi32`), storing the result in `echo_chamber_`.
- **AVX-512 Conflict Detection (`VPCONFLICTD`):** On extraction (`extract_and_decouple`), the full 512-bit envelope is loaded with `_mm512_load_si512` and evaluated with `_mm512_conflict_epi32` to compute its intra-vector 32-bit lane collision graph. The receiver independently reconstructs the expected 512-bit vector and its expected collision graph, then verifies both structural graph equality and lane-wise data equality via `_mm512_cmpeq_epi32_mask`.
- **Branchless Identity Revocation:** Instead of throwing on mismatch, `out_type_id` is masked with `validity_mask == 0xFFFF ? 0xFFFFFFFF : 0x00000000`, revoking the type ID to `0x0` when any lane or conflict-graph check fails.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/security/autologous_isomorphism.hpp`](../../../include/slabflux/security/autologous_isomorphism.hpp)
- **Namespace:** `slabflux::security`
- **Verified Symbols & Invariants:**
  - `template <typename T> class alignas(64) autologous_isomorphism`:
    - Compile-time constraints: `sizeof(T) <= 32` and `std::is_trivially_copyable_v<T>`.
    - Layout: 256-bit `union` (`type_id_` + `payload_bytes_[28]` aliased with `__m256i core_data_`) followed by `__m256i echo_chamber_`.
    - `embed_symmetry(uint32_t sequence_clock)`: Uses `_mm256_load_si256`, `_mm256_set1_epi32`, `_mm256_shuffle_epi32(data, _MM_SHUFFLE(0, 1, 2, 3))`, `_mm256_xor_si256`, and `_mm256_store_si256`.
    - `extract_and_decouple(uint32_t sequence_clock, uint32_t& out_type_id) const`: Uses `_mm512_load_si512`, `_mm512_conflict_epi32`, `_mm512_inserti64x4`, `_mm512_castsi256_si512`, and `_mm512_cmpeq_epi32_mask` to compute `validity_mask = graph_mask & data_mask`, then sets `out_type_id = type_id_ & (validity_mask == 0xFFFF ? 0xFFFFFFFF : 0x00000000)` and copies `payload_bytes_` to `output`.

## 3. References
1. **Intel Corporation**. *Intel Architecture Instruction Set Extensions Programming Reference*. Section on Conflict Detection Instructions (CDI) and cross-lane evaluations.
2. **Szefer, V.** (2019). *Survey of Microarchitectural Side and Covert Channels, Attacks, and Defenses*. Journal of Hardware and Systems Security.
3. **Kc, U., et al.** (2020). *Hardware-Assisted Memory Safety*. IEEE Transactions on Dependable and Secure Computing.
