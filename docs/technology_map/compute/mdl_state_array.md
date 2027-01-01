# SlabFlux Compute: MDL State Array ([`mdl_state_array.hpp`](../../../include/slabflux/compute/mdl_state_array.hpp))

## 1. Architectural Overview
Standard C-arrays and `std::array` store raw values in DRAM without temporal or integrity binding, leaving long-lived in-memory state vulnerable to silent hardware bit-rot and Rowhammer bit-flips. Adding software checksums or exception-based validation on every read would introduce branching and cache-line thrashing on the deterministic hot path. `slabflux::compute::mdl_state_array` (Minkowski Data Lattice State Array)—the 5th Pillar of the Quintipartite Hardware Defense—solves this by serving as a fixed-capacity, 64-byte-aligned drop-in state container for deterministic `StateLogic` definitions. It wraps each element in `slabflux::sys::spacetime_envelope<T>` to fuse data-at-rest to the temporal Logical Sequence Number (LSN) Light-Cone via `write_sealed`, and validates reads branchlessly against `expected_lsn` via `read_subsumed` and `bulk_subsumption_read`.

- **Namespace**: `slabflux::compute`
- **Execution & Memory Model**: Fixed-capacity, cache-line-aligned (`alignas(64)`) array of `spacetime_envelope<T>` elements with forced-inline (`SLAB_FORCE_INLINE`) element and bulk accessors.
- **Integrity Model**: Grants live CPU memory immunity to Rowhammer and bit-rot via Lorentz Subsumption, automatically zeroing corrupted lanes without branching.

## 2. Data Structures, Memory Layout & Alignment
### `mdl_state_array<typename T, size_t Capacity>` (`alignas(64)`)
- **Compile-time constraints**:
  - `static_assert(Capacity > 0, "MDL array capacity must be non-zero");`
  - `static_assert(Capacity % 16 == 0, "MDL array capacity must be a multiple of 16 for SIMD vectorization");`
- **Fields**:
  - `slabflux::sys::spacetime_envelope<T> matrix_[Capacity]` — Private storage array shielded by Minkowski Spacetime Geometry.

## 3. Algorithms, Concurrency & Invariants
- **Sealed Write (`write_sealed`)**: Constructs a `slabflux::sys::spacetime_envelope<T>(payload)` at `matrix_[index]` and immediately anchors it to `current_lsn` via `matrix_[index].anchor_to_lightcone(current_lsn)`.
- **Subsumed Read (`read_subsumed`)**: Calls `matrix_[index].extract_via_subsumption(expected_lsn)`. If the envelope's integrity check fails against `expected_lsn`, the envelope natively returns zero without branching.
- **Bulk Subsumption Sweep (`bulk_subsumption_read`)**: Iterates `0 .. Capacity - 1` with `#pragma GCC unroll 4` (enabled cleanly by `Capacity % 16 == 0`), extracting each element via `matrix_[i].extract_via_subsumption(expected_lsn)` into `out_buffer[i]`.

## 4. Public API & Signatures
- `template <typename T, size_t Capacity> class alignas(64) mdl_state_array`
  - `constexpr mdl_state_array() noexcept = default`
  - `SLAB_FORCE_INLINE void write_sealed(size_t index, const T& payload, uint64_t current_lsn) noexcept`
  - `SLAB_FORCE_INLINE T read_subsumed(size_t index, uint64_t expected_lsn) const noexcept`
  - `SLAB_FORCE_INLINE void bulk_subsumption_read(T* out_buffer, uint64_t expected_lsn) const noexcept`

## 5. Internal Dependencies
- [`slabflux/sys/spacetime_envelope.hpp`](../../../include/slabflux/sys/spacetime_envelope.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
