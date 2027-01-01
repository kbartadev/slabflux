# SlabFlux Net: Autologous Isomorphism ([`slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp))

## 1. Architectural Overview
Verifying payload integrity across lock-free SPSC conduits or shared memory with standard arithmetic checksums, cryptographic MACs, or OS-level memory barriers adds scalar latency, branching overhead, or pipeline stalls; furthermore, throwing exceptions or taking locks on torn or corrupted reads breaks deterministic hot-path execution.

Within `slabflux::net`, `autologous_isomorphism<T>` provides the Autologous Conflict Isomorphism Envelope (ACI), a 64-byte (`alignas(64)`), wait-free, branchless, and register-resident integrity mechanism for POD payloads up to 28 bytes traversing SPSC conduits or shared memory between threads. Upstream producers (such as `bimodal_shield_wiring`) call `embed_symmetry(sequence_clock)` to entangle the payload with an ephemeral clock before pushing the envelope, and downstream consumers call `extract_and_decouple(sequence_clock)`, which uses hardware-native AVX-512 conflict detection (`VPCONFLICTD` / `_mm512_conflict_epi32`) to validate structural self-similarity against `sequence_clock`. Corrupted or torn envelopes are neither quarantined nor allowed to throw exceptions or halt the pipeline; instead, `extract_and_decouple` branchlessly revokes `type_id_` to `0` so the downstream dispatch pipeline silently ignores them. Use this envelope for inter-thread conduit handoffs requiring branchless, hardware-accelerated integrity verification.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename T> class alignas(64) autologous_isomorphism`
Cache-line-aligned (`alignas(64)`) 64-byte (512-bit) envelope containing a 256-bit core data region and a 256-bit temporal reflection vector.

- **Compile-Time Constraints (`static_assert`)**:
  - `sizeof(T) <= 32`: `"Payload must fit within half the structural reflection boundary (32 bytes)"`
  - `std::is_trivially_copyable_v<T>`: `"Payload must be strict POD"`
  - Note: Because `type_id_` occupies the first 4 bytes of the 32-byte `core_data_` union, `payload_bytes_` is 28 bytes; callers must ensure `sizeof(T) <= 28` in practice to avoid overflowing `payload_bytes_` during `__builtin_memcpy`.
- **Private Fields**:
  - Anonymous `union` (32 bytes, 256 bits):
    - Anonymous `struct`:
      - `uint32_t type_id_` — 32-bit event/route type identifier (`0` denotes void/decoupled).
      - `uint8_t payload_bytes_[28]` — Raw byte storage for payload `T`.
    - `__m256i core_data_` — 256-bit SIMD view of `{type_id_, payload_bytes_}`.
  - `__m256i echo_chamber_` — 256-bit Temporal Reflection Vector storing the permuted, clock-entangled echo of `core_data_`.

## 3. Algorithms, Concurrency & Invariants
1. **Symmetry Embedding (`embed_symmetry`)**:
   - Loads `core_data_` into a 256-bit register (`_mm256_load_si256`).
   - Broadcasts `sequence_clock` across eight 32-bit lanes (`_mm256_set1_epi32`).
   - Permutes the 32-bit lanes of `core_data_` using `_mm256_shuffle_epi32(data, _MM_SHUFFLE(0, 1, 2, 3))` (reversing the 32-bit lane order within each 128-bit half), then XORs with `t_mod` (`_mm256_xor_si256`) and stores into `echo_chamber_` (`_mm256_store_si256`).
2. **Collision Graph Validation & Ontological Decoupling (`extract_and_decouple`)**:
   - Loads the entire 512-bit object (`this`) via `_mm512_load_si512`.
   - Computes the live 16-lane 32-bit collision graph via `_mm512_conflict_epi32(full_vector)` (`VPCONFLICTD`), which compares each 32-bit lane against all preceding lanes and outputs a bitmask of duplicate lanes.
   - Reconstructs `expected_echo` from `core_data_` and `sequence_clock`, combines `expected_data` and `expected_echo` into `expected_full` via `_mm512_inserti64x4(_mm512_castsi256_si512(expected_data), expected_echo, 1)`, and computes `expected_graph = _mm512_conflict_epi32(expected_full)`.
   - Evaluates two 16-bit AVX-512 mask comparisons:
     - `graph_mask = _mm512_cmpeq_epi32_mask(collision_graph, expected_graph)` (structural isomorphism check).
     - `data_mask = _mm512_cmpeq_epi32_mask(full_vector, expected_full)` (temporal integrity check).
     - `validity_mask = graph_mask & data_mask`.
   - Copies `payload_bytes_` into `T output` via `__builtin_memcpy`.
   - Branchlessly computes `extracted_type = type_id_ & (validity_mask == 0xFFFF ? 0xFFFFFFFF : 0x00000000)`. If any lane mismatches (`validity_mask != 0xFFFF`), `extracted_type` becomes `0`.

## 4. Public API & Signatures
- `constexpr autologous_isomorphism() noexcept` — Zero-initializes `core_data_` and `echo_chamber_`.
- `explicit autologous_isomorphism(uint32_t type_id, const T& payload) noexcept` — Initializes `type_id_` and copies `sizeof(T)` bytes from `payload` into `payload_bytes_`.
- `SLAB_FORCE_INLINE void embed_symmetry(uint32_t sequence_clock) noexcept` — Entangles `core_data_` with `sequence_clock` and writes `echo_chamber_`.
- `SLAB_FORCE_INLINE std::pair<uint32_t, T> extract_and_decouple(uint32_t sequence_clock) const noexcept` — Validates the 512-bit collision graph and temporal echo against `sequence_clock`; returns `{type_id_, output}` if `validity_mask == 0xFFFF`, or `{0, output}` otherwise.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
