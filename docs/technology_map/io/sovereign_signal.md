# SlabFlux Conduit: Sovereign Signal ([`sovereign_signal.hpp`](../../../include/slabflux/compute/sovereign_signal.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Legacy software checksums, CRCs, and quarantine arbiters add serial compute latency and branch-heavy validation paths, and do not neutralize corrupted envelopes in place when bit-flips or stray pointer overwrites occur.
- **What It Is For & Where It Fits:** `slabflux::compute::sovereign_signal<T>` is a 64-byte, cache-line-aligned integrity envelope implementing Symplectic Resonance Fencing (SRF) for trivially copyable payloads `T` up to 32 bytes (used, for example, in `slabflux::net::bimodal_shield_wiring`). It seals payloads with an LSN-entangled conjugate vector (`seal(uint64_t lsn)`) and verifies orthogonality in a single AVX-512 check (`validate_and_vaporize()`), zeroing the entire 64-byte envelope in place if corruption is detected. Use it to wrap small hot-path signals requiring deterministic, hardware-accelerated integrity verification.

## 1. Architectural Overview
- **Namespace**: `slabflux::compute`
- **Role in SlabFlux**: `sovereign_signal<T>` is a 64-byte, cache-line-aligned, zero-copy, zero-syscall integrity envelope implementing **Symplectic Resonance Fencing (SRF)**. It replaces legacy checksums, CRCs, and quarantine arbiters with an algebraic orthogonality check executed via AVX2/AVX-512 SIMD instructions.
- **Execution & Memory Model**: Encases a trivially copyable payload `T` (up to 32 bytes) in the lower 32 bytes of a 64-byte matrix $M = [D, D^\dagger]$ alongside a 32-byte conjugate vector $D^\dagger$ in the upper 32 bytes.
- **Concurrency & Safety Model**: When `validate_and_vaporize()` detects any fracture in the symplectic invariant (e.g., bit-flips or rogue pointer overwrites), it performs **Topological Vaporization**, overwriting the entire 64-byte envelope in-place with zeros (`_mm512_setzero_si512()`).

## 2. Data Structures, Memory Layout & Alignment

### `template <typename T> class alignas(64) sovereign_signal`
- **Compile-Time Constraints**:
  - `static_assert(sizeof(T) <= 32, "Payload exceeds SRF geometric boundary (Max 32 bytes)");`
  - `static_assert(std::is_trivially_copyable_v<T>, "Payload must be a trivial POD type");`
- **Memory Layout (64 bytes total, `alignas(64)`)**:
  - `union { T payload_; int16_t d_[16]; }` (lower 32 bytes): Payload vector $D$. Union padding is zero-initialized on construction.
  - `int16_t d_dagger_[16]` (upper 32 bytes): Conjugate vector $D^\dagger$.

## 3. Algorithms, Concurrency & Invariants
1. **Conjugate Entanglement (`seal(uint64_t lsn)`)**:
   - Loads `d_` into a 256-bit AVX2 register (`_mm256_load_si256`).
   - Swaps adjacent 16-bit elements via `_mm256_shufflelo_epi16` / `_mm256_shufflehi_epi16` with `_MM_SHUFFLE(2, 3, 0, 1)` and negates even-indexed lanes (`[-1, 1, ...]`) via `_mm256_mullo_epi16` to form $D' = [-d_1, d_0, -d_3, d_2, \dots]$.
   - Derives a 16-bit LSN temporal hash `h = static_cast<uint16_t>(lsn ^ (lsn >> 32))`, adds odd-indexed lane offsets `[1, 1, 3, 3, ..., 15, 15]`, and sets bit 0 (`_mm256_or_si256(..., 1)`) to guarantee odd scaling factors $K$.
   - Computes $D^\dagger = D' \cdot K$ modulo $2^{16}$ (`_mm256_mullo_epi16`) and stores the result into `d_dagger_`.
2. **Resonance Validation & Topological Vaporization (`validate_and_vaporize()`)**:
   - Loads the entire 64-byte matrix $M = [D, D^\dagger]$ with `_mm512_load_si512` and permutes 128-bit lanes (`_mm512_shuffle_i64x2(..., _MM_SHUFFLE(1, 0, 3, 2))`) to form $M' = [D^\dagger, D]$.
   - Computes `_mm512_madd_epi16(m, m_conj)`, which evaluates $(d_{2i} \cdot d^\dagger_{2i} + d_{2i+1} \cdot d^\dagger_{2i+1})$ for each adjacent 16-bit pair.
   - Masks each 32-bit lane with `0xFFFF` (verifying cancellation in the 16-bit modular ring) and compares against zero via `_mm512_cmpeq_epi32_mask`.
   - If `mask != 0xFFFF` (`[[unlikely]]`), zeroes all 64 bytes of `*this` via `_mm512_store_si512` and returns `false`; otherwise returns `true`.
3. **Void Check (`is_void()`)**:
   - Loads `*this` into a `__m512i` and returns `true` iff all 16 32-bit lanes equal zero (`mask == 0xFFFF`).

## 4. Public API & Signatures
- **Constructors**:
  ```cpp
  constexpr sovereign_signal() noexcept
  explicit sovereign_signal(const T& data) noexcept
  ```
- **Integrity Operations**:
  ```cpp
  SLAB_FORCE_INLINE void seal(uint64_t lsn) noexcept
  SLAB_FORCE_INLINE bool validate_and_vaporize() noexcept
  SLAB_FORCE_INLINE bool is_void() const noexcept
  ```
- **Payload Accessors**:
  ```cpp
  SLAB_FORCE_INLINE const T& payload() const noexcept
  SLAB_FORCE_INLINE T& payload() noexcept
  ```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
