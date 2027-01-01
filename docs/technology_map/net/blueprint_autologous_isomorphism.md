# Blueprint: autologous_isomorphism.hpp

**Header:** [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)

## 1. Architectural Role
`autologous_isomorphism` implements the Autologous Conflict Isomorphism (ACI) integrity envelope in `slabflux::net`. It protects small, trivially copyable payloads transported across shared-memory or inter-thread conduits by entangling a 256-bit core data vector (`type_id_` + `payload_bytes_`) with a 256-bit temporal reflection vector (`echo_chamber_`) and validating the resulting 512-bit vector via AVX-512 conflict detection (`_mm512_conflict_epi32` / `VPCONFLICTD`).

Instead of throwing exceptions or branching on failure, `extract_and_decouple` performs branchless **Ontological Decoupling**: if the collision graph or data comparison fails, it revokes the payload's type identity by zeroing the returned `type_id` (`0`), allowing downstream dispatchers to treat corrupted entries as no-ops.

## 2. Core Components & API Quick-Reference
- **Class**: `template <typename T> class alignas(64) autologous_isomorphism` (`namespace slabflux::net`)
  - **Compile-time constraints**:
    - `sizeof(T) <= 32`
    - `std::is_trivially_copyable_v<T>`
  - **Internal layout (64-byte aligned, 512-bit total)**:
    - `core_data_` (`__m256i`): unioned with `{ uint32_t type_id_; uint8_t payload_bytes_[28]; }`
    - `echo_chamber_` (`__m256i`): temporal reflection vector
  - **Constructors**:
    - `constexpr autologous_isomorphism() noexcept` — zero-initializes `core_data_` and `echo_chamber_`.
    - `explicit autologous_isomorphism(uint32_t type_id, const T& payload) noexcept` — stores `type_id` and copies `sizeof(T)` bytes of `payload` into `payload_bytes_`.
  - **Methods**:
    - `SLAB_FORCE_INLINE void embed_symmetry(uint32_t sequence_clock) noexcept` — loads `core_data_`, reverses 32-bit lanes via `_mm256_shuffle_epi32(data, _MM_SHUFFLE(0, 1, 2, 3))`, XORs with `_mm256_set1_epi32(sequence_clock)`, and stores into `echo_chamber_`.
    - `SLAB_FORCE_INLINE std::pair<uint32_t, T> extract_and_decouple(uint32_t sequence_clock) const noexcept` — loads the 512-bit envelope (`_mm512_load_si512`), computes `_mm512_conflict_epi32` on both the live vector and the reconstructed expected vector, checks `graph_mask & data_mask == 0xFFFF`, and returns `{extracted_type, output}` where `extracted_type` is `type_id_` on full match or `0` on mismatch.

## 3. Integration & Constraints
- **Alignment & SIMD**: Requires AVX-512F/CD (`_mm512_load_si512`, `_mm512_conflict_epi32`, `_mm512_cmpeq_epi32_mask`) and AVX2 (`_mm256_*`). The class is `alignas(64)` for 512-bit aligned loads.
- **Type-ID Convention**: `0` is reserved as the revoked/void type identity; valid payloads must use non-zero `type_id` values.
- **Payload Size Note**: Although `static_assert` checks `sizeof(T) <= 32`, `payload_bytes_` is `28` bytes (`32 - sizeof(uint32_t)` for `type_id_`). Keep `sizeof(T) <= 28` to avoid out-of-bounds writes into `echo_chamber_` prior to `embed_symmetry`.
- **Header**: [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
- **Sibling Docs**: [autologous_isomorphism.md](autologous_isomorphism.md), [foundation_autologous_isomorphism.md](foundation_autologous_isomorphism.md), [blueprint_bimodal_shield_wiring.md](blueprint_bimodal_shield_wiring.md)
