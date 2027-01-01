# SlabFlux Security/Net: Autologous Isomorphism ([`autologous_isomorphism.hpp`](../../../include/slabflux/security/autologous_isomorphism.hpp))

## 1. Architectural Overview
Namespace: `slabflux::security`

When payloads cross asynchronous thread boundaries via lock-free shared-memory queues—such as from Network Ingress to the Compute Engine—memory corruption, torn writes, or temporal desynchronization (stale or replayed entries) can silently corrupt downstream compute state. Traditional defenses such as software CRC/hash checks, RTTI type checks, or conditional error-handling branches add scalar latency, branch-misprediction penalties, and control-flow divergence on the compute hot path.

`autologous_isomorphism` (Autologous Conflict Isomorphism Envelope, ACI) is a zero-branching, 64-byte-aligned integrity and identity-enforcement wrapper in `slabflux::security` that pairs a 32-byte payload/type header (`type_id_` and 28-byte payload storage) with a clock-entangled 256-bit reflection vector (`echo_chamber_`). Producers such as `bimodal_shield_wiring` on the I/O ingress thread bind the payload and `type_id_` to an ephemeral `sequence_clock` via `embed_symmetry()`, and downstream compute consumers validate both structural collision graphs (`VPCONFLICTD`) and temporal state via `extract_and_decouple()`, zeroing `out_type_id` branchlessly on mismatch. It is designed to guard small POD payloads (`<= 32` bytes, with 28-byte payload storage alongside `type_id_`) across lock-free SPSC/MPSC shared-memory conduits without RTTI, virtual pointers, or scalar error branches.

- **Execution & Memory Model:** Occupies a single 64-byte cache-line-aligned (`alignas(64)`) 512-bit block composed of two 256-bit halves (`core_data_` and `echo_chamber_`). All methods are `SLAB_FORCE_INLINE` and `noexcept`.
- **Concurrency Model:** Designed for single-producer embedding (`embed_symmetry`) prior to pushing into a lock-free queue, followed by single-consumer validation (`extract_and_decouple`) on the compute thread.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename T> class alignas(64) autologous_isomorphism`
- **Compile-Time Constraints:**
  - `static_assert(sizeof(T) <= 32, "Payload must fit within half the structural reflection boundary (32 bytes)");`
  - `static_assert(std::is_trivially_copyable_v<T>, "Payload must be strict POD");`
  - *(Note on physical layout)*: `payload_bytes_` is 28 bytes alongside the 4-byte `uint32_t type_id_` inside the 32-byte `core_data_` union.
- **Private Members:**
  - Anonymous `union` (256-bit / 32-byte `core_data_`):
    - `struct { uint32_t type_id_; uint8_t payload_bytes_[28]; };`
    - `__m256i core_data_;`
  - `__m256i echo_chamber_;` — 256-bit temporal reflection vector.

## 3. Algorithms, Concurrency & Invariants
- **Symmetry Embedding (`embed_symmetry`):**
  1. Loads `core_data_` (`_mm256_load_si256`).
  2. Broadcasts `sequence_clock` into `t_mod = _mm256_set1_epi32(sequence_clock)`.
  3. Permutes the 32-bit lanes of `core_data_` via `_mm256_shuffle_epi32(data, _MM_SHUFFLE(0, 1, 2, 3))` and XORs with `t_mod`.
  4. Stores the resulting temporal reflection into `echo_chamber_` (`_mm256_store_si256`).
- **Conflict Graph Validation & Ontological Decoupling (`extract_and_decouple`):**
  1. Loads the entire 512-bit envelope via `_mm512_load_si512(this)`.
  2. Computes the live 32-bit lane collision graph with `_mm512_conflict_epi32(full_vector)` (`VPCONFLICTD`).
  3. Reconstructs `expected_echo` from `core_data_` and the expected `sequence_clock`, forms `expected_full` (`_mm512_inserti64x4`), and computes `expected_graph = _mm512_conflict_epi32(expected_full)`.
  4. Computes two 16-bit lane masks:
     - `graph_mask = _mm512_cmpeq_epi32_mask(collision_graph, expected_graph)` (structural isomorphism check).
     - `data_mask = _mm512_cmpeq_epi32_mask(full_vector, expected_full)` (temporal integrity check).
     - `validity_mask = graph_mask & data_mask`.
  5. Copies `payload_bytes_` into `T output` and branchlessly resolves `out_type_id`:
     - `out_type_id = type_id_ & (validity_mask == 0xFFFF ? 0xFFFFFFFF : 0x00000000);`
     - If any lane mismatches (`validity_mask != 0xFFFF`), `out_type_id` is revoked to `0x0` (VOID), causing downstream `type_id`-based dispatchers to silently skip the corrupted envelope without throwing or branching.

## 4. Public API & Signatures

### `template <typename T> class alignas(64) autologous_isomorphism`
- `constexpr autologous_isomorphism() noexcept` — Zero-initializes `core_data_` and `echo_chamber_`.
- `explicit autologous_isomorphism(uint32_t type_id, const T& payload) noexcept` — Sets `type_id_` and copies `sizeof(T)` bytes from `payload` into `payload_bytes_`.
- `SLAB_FORCE_INLINE void embed_symmetry(uint32_t sequence_clock) noexcept` — Computes and stores the clock-entangled reflection vector in `echo_chamber_`.
- `SLAB_FORCE_INLINE T extract_and_decouple(uint32_t sequence_clock, uint32_t& out_type_id) const noexcept` — Validates the 512-bit collision graph and data against `sequence_clock`, sets `out_type_id` (`0` if corrupted), and returns the extracted `T`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
