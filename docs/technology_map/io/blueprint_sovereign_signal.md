# Blueprint: sovereign_signal.hpp

**Header:** [`include/slabflux/compute/sovereign_signal.hpp`](../../../include/slabflux/compute/sovereign_signal.hpp)

## 1. Architectural Role
Zero-copy, zero-syscall integrity envelope in `slabflux::compute` implementing Symplectic Resonance Fencing (SRF). It pairs a compact payload with a 32-byte LSN-entangled mathematical conjugate inside a 64-byte cache-line-aligned matrix, enabling 512-bit SIMD integrity verification and immediate zeroing ("Topological Vaporization") if memory corruption or bit-flips occur.

## 2. Core Components & API Quick-Reference
- **`template <typename T> class alignas(64) sovereign_signal`**
  - **Compile-Time Guards:** `sizeof(T) <= 32` and `std::is_trivially_copyable_v<T>`.
  - **Layout (64 bytes):**
    - Lower 32 bytes: `union { T payload_; int16_t d_[16]; };`
    - Upper 32 bytes: `int16_t d_dagger_[16];`
  - **Constructors:**
    - `constexpr sovereign_signal() noexcept` — Zero-initializes both `d_` and `d_dagger_`.
    - `explicit sovereign_signal(const T& data) noexcept` — Zero-initializes union padding and `d_dagger_`, then copies `data` into `payload_`.
  - **`SLAB_FORCE_INLINE void seal(uint64_t lsn) noexcept`**
    - Loads `d_` into a 256-bit AVX2 register (`__m256i`), swaps adjacent 16-bit elements, negates even indices, and multiplies by an odd 16-bit scaling vector derived from `lsn ^ (lsn >> 32)` to store `d_dagger_`.
  - **`SLAB_FORCE_INLINE bool validate_and_vaporize() noexcept`**
    - Loads the 64-byte envelope (`__m512i`), permutes `[D, D^\dagger]` to `[D^\dagger, D]`, computes `_mm512_madd_epi16`, and masks to the 16-bit modular ring (`0xFFFF`).
    - If any lane is non-zero (`mask != 0xFFFF`), overwrites the entire 64-byte object with zeros via `_mm512_store_si512` and returns `false`; otherwise returns `true`.
  - **`SLAB_FORCE_INLINE bool is_void() const noexcept`** — Returns `true` if all 64 bytes are zero (`_mm512_cmpeq_epi32_mask(..., 0) == 0xFFFF`).
  - **`SLAB_FORCE_INLINE const T& payload() const noexcept` / `T& payload() noexcept`** — Direct accessors for `payload_`.

## 3. Integration & Constraints
- **ISA Requirements:** `seal()` requires AVX2 (`<immintrin.h>`); `validate_and_vaporize()` and `is_void()` require AVX-512 (`__m512i`, `__mmask16`).
- **Alignment:** `alignas(64)` is mandatory because `validate_and_vaporize()` and `is_void()` execute aligned `_mm512_load_si512` / `_mm512_store_si512` instructions on `this`.
- **Payload Limits:** Payloads must be trivially copyable POD types of at most 32 bytes.
- **Dependencies:** [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp).
