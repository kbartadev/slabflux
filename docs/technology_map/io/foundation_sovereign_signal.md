# Foundation: sovereign_signal.hpp

**Header:** [`include/slabflux/compute/sovereign_signal.hpp`](../../../include/slabflux/compute/sovereign_signal.hpp)

## 1. Theoretical & Hardware Foundation

`sovereign_signal` implements an in-memory integrity envelope ("Symplectic Resonance Fencing") that fits inside a single 64-byte cache line (`alignas(64)`). Rather than computing multi-round CRCs or cryptographic MACs, it pairs a 32-byte payload vector $D \in \mathbb{Z}_{2^{16}}^{16}$ with a 32-byte temporal conjugate vector $D^\dagger \in \mathbb{Z}_{2^{16}}^{16}$.

During `seal(lsn)`, adjacent 16-bit elements of $D$ are swapped and alternatingly negated to form $D' = [-d_1, d_0, -d_3, d_2, \dots]$, then scaled element-wise in $\mathbb{Z}_{2^{16}}$ by an odd temporal key vector $K(\text{lsn})$ derived from the 64-bit Logical Sequence Number (`lsn`). Because each pair $(d_{2i}, d_{2i+1})$ is orthogonal to $(-d_{2i+1} k_{2i}, d_{2i} k_{2i+1})$ when $k_{2i} = k_{2i+1}$, their 16-bit modular dot product cancels to zero:
$$d_{2i} \cdot (-d_{2i+1} k_{2i}) + d_{2i+1} \cdot (d_{2i} k_{2i}) \equiv 0 \pmod{2^{16}}.$$

Validation loads the full 64-byte cache line into a 512-bit AVX-512 register, swaps the 256-bit halves $[D, D^\dagger] \mapsto [D^\dagger, D]$, and evaluates `_mm512_madd_epi16` across all 16 pairs simultaneously, masking to the lower 16 bits (`0xFFFF`). Any bit flip or memory corruption breaks orthogonality, triggering immediate zero-overwriting of the 64-byte slot (`_mm512_store_si512` with zero) to prevent corrupted data from propagating.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/compute/sovereign_signal.hpp`](../../../include/slabflux/compute/sovereign_signal.hpp)
- **Namespace:** `slabflux::compute`
- **Primary Symbol:** `template <typename T> class alignas(64) sovereign_signal`
- **Key Invariants & Implementation Details:**
  - **Compile-Time Constraints:** `static_assert(sizeof(T) <= 32)` and `static_assert(std::is_trivially_copyable_v<T>)`.
  - **Memory Layout:** 64-byte matrix `M = [D, D^\dagger]` composed of a union (`T payload_` / `int16_t d_[16]`) followed by `int16_t d_dagger_[16]`. Constructors deterministically zero-initialize `d_` and `d_dagger_`.
  - **Sealing (`SLAB_FORCE_INLINE void seal(uint64_t lsn) noexcept`):** Uses AVX2 intrinsics (`_mm256_load_si256`, `_mm256_shufflelo_epi16`, `_mm256_shufflehi_epi16`, `_mm256_mullo_epi16`, `_mm256_add_epi16`, `_mm256_or_si256`, `_mm256_store_si256`) to compute and store `d_dagger_`.
  - **Validation (`SLAB_FORCE_INLINE bool validate_and_vaporize() noexcept`):** Uses AVX-512 intrinsics (`_mm512_load_si512`, `_mm512_shuffle_i64x2`, `_mm512_madd_epi16`, `_mm512_and_si512`, `_mm512_cmpeq_epi32_mask`). If `mask != 0xFFFF`, zeroes the 64-byte slot via `_mm512_store_si512` and returns `false`.
  - **Void Check & Accessors:** `is_void() const noexcept` tests all 16 32-bit lanes against zero via `_mm512_cmpeq_epi32_mask`; `payload()` provides `const T&` and `T&` access.

## 3. References

1. **Intel Corporation**. *Intel Intrinsics Guide / AVX-512 & AVX2 Instructions Reference* (`_mm512_madd_epi16`, `_mm512_shuffle_i64x2`, `_mm256_mullo_epi16`).
2. **Mellor-Crummey, J. M.** (1991). *Concurrent Queue Operations*. (Lock-free spatial integrity across thread boundaries).
