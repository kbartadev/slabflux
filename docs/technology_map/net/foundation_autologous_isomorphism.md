# Foundation: autologous_isomorphism.hpp

**Header:** [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)

## 1. Theoretical & Hardware Foundation

`autologous_isomorphism` implements a 64-byte (`alignas(64)`) lock-free integrity envelope that pairs a 256-bit payload-and-type vector with a 256-bit temporal reflection vector (`echo_chamber_`) inside a single L1 cache line.

1. **AVX-512 Conflict Detection (`VPCONFLICTD`)**: On verification, the full 512-bit envelope is loaded via `_mm512_load_si512` and passed to `_mm512_conflict_epi32`. This instruction compares every 32-bit lane against all preceding 32-bit lanes and produces a bitmask of duplicate values, forming a deterministic collision graph across the two 256-bit halves.
2. **Temporal Sequence Entanglement**: `embed_symmetry(uint32_t sequence_clock)` permutes the 32-bit lanes of `core_data_` using `_mm256_shuffle_epi32` with `_MM_SHUFFLE(0, 1, 2, 3)` and XORs the result with `_mm256_set1_epi32(sequence_clock)` into `echo_chamber_`. Any single-bit corruption or sequence-clock mismatch alters both the 512-bit data lanes and the resulting `VPCONFLICTD` collision graph.
3. **Branchless Ontological Decoupling**: `extract_and_decouple(uint32_t sequence_clock)` reconstructs the expected 512-bit vector and expected collision graph, then computes `graph_mask` and `data_mask` using `_mm512_cmpeq_epi32_mask`. Rather than throwing or branching on failure, it revokes the payload's type identity to `0` (`type_id_ & (validity_mask == 0xFFFF ? 0xFFFFFFFF : 0x00000000)`), causing downstream dispatchers to treat the envelope as a no-op.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
- **Primary Class:** `slabflux::net::autologous_isomorphism<T>` (`alignas(64)`, requires `sizeof(T) <= 32` and `std::is_trivially_copyable_v<T>`).
- **Layout:**
  - `core_data_` (`__m256i` unioned with `uint32_t type_id_` and `uint8_t payload_bytes_[28]`).
  - `echo_chamber_` (`__m256i`).
- **Key Methods:**
  - `embed_symmetry(uint32_t sequence_clock)`: Generates the clock-entangled permutation in `echo_chamber_`.
  - `extract_and_decouple(uint32_t sequence_clock) const`: Validates the `VPCONFLICTD` collision graph and lane equality, returning `std::pair<uint32_t, T>` with `type_id` zeroed on mismatch.

## 3. References

1. **Intel Corporation**. *Intel Architecture Instruction Set Extensions*. (Reference for `VPCONFLICTD` conflict detection hardware mechanisms).
2. **Herlihy, M.** (1991). *Wait-free synchronization*. ACM Transactions on Programming Languages and Systems.
