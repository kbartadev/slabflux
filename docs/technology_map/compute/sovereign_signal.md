# SlabFlux Compute: Sovereign Signal ([`sovereign_signal.hpp`](../../../include/slabflux/compute/sovereign_signal.hpp))

## 1. Architectural Overview
Verifying message integrity with separate CRC32 trailers, out-of-band hashes, or quarantine queues requires extra memory loads, conditional validation branches, and multi-step error handling. Decoupled integrity metadata also expands cache footprint and increases the risk of partial or torn reads.

In `slabflux::compute`, `sovereign_signal<T>` implements **Symplectic Resonance Fencing (SRF)**—a zero-copy, zero-syscall integrity envelope for small POD payloads ($\le 32$ bytes). Rather than relying on separate CRC32 trailers or quarantine arbiters, it pairs the 32-byte payload with a 32-byte LSN-entangled mathematical conjugate in a single 64-byte cache-line-aligned (`alignas(64)`) envelope that fits a single AVX-512 `__m512i` register and a single L1 cache line. Upstream producers call `seal(lsn)`, and downstream compute stages call `validate_and_vaporize()` to verify integrity in a single AVX-512 integer FMA (`_mm512_madd_epi16`) pass or zero corrupted envelopes in-place. All operations are `SLAB_FORCE_INLINE` and `noexcept` with zero dynamic allocation.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename T> class alignas(64) sovereign_signal`
- **Compile-Time Constraints:**
  - `static_assert(sizeof(T) <= 32, "Payload exceeds SRF geometric boundary (Max 32 bytes)");`
  - `static_assert(std::is_trivially_copyable_v<T>, "Payload must be a trivial POD type");`
- **64-Byte Symplectic Matrix $M = [D, D^\dagger]$:**
  - `union { T payload_; int16_t d_[16]; };` — Lower 32 bytes holding payload vector $D$ as 16 signed 16-bit lanes.
  - `int16_t d_dagger_[16];` — Upper 32 bytes holding the conjugate vector $D^\dagger$.
  - Constructors zero-initialize both `d_` and `d_dagger_` (`: d_{0}, d_dagger_{0}`) so any union padding bytes are deterministically zeroed.

## 3. Algorithms, Concurrency & Invariants
- **Sealing (`seal(uint64_t lsn)`):**
  1. Loads `d_` into a 256-bit register (`_mm256_load_si256`).
  2. Swaps adjacent 16-bit elements via `_mm256_shufflelo_epi16` / `_mm256_shufflehi_epi16` with `_MM_SHUFFLE(2, 3, 0, 1)`.
  3. Negates even-indexed 16-bit lanes by multiplying with `[-1, 1, -1, 1, ...]` (`_mm256_mullo_epi16`) to form $D' = [-d_1, d_0, -d_3, d_2, \dots]$.
  4. Derives a 16-bit temporal key `h = static_cast<uint16_t>(lsn ^ (lsn >> 32))`, adds lane-varying offsets `[1, 1, 3, 3, 5, 5, ..., 15, 15]`, and ORs with `1` (`_mm256_or_si256(..., _mm256_set1_epi16(1))`) to guarantee odd scaling factors.
  5. Computes $D^\dagger = D' \cdot K$ via `_mm256_mullo_epi16` and stores the result into `d_dagger_` (`_mm256_store_si256`).
- **Validation & Topological Vaporization (`validate_and_vaporize()`):**
  1. Loads the entire 64-byte matrix $M = [D, D^\dagger]$ into `__m512i m` (`_mm512_load_si512`).
  2. Permutes to $M' = [D^\dagger, D]$ via `_mm512_shuffle_i64x2(m, m, _MM_SHUFFLE(1, 0, 3, 2))`.
  3. Computes pairwise 16-bit dot-products `dot = _mm512_madd_epi16(m, m_conj)`. Because $D^\dagger$ is truncated to 16-bit modular arithmetic in `seal()`, intact pairs cancel to `0` modulo $2^{16}$.
  4. Masks to the lower 16 bits (`_mm512_and_si512(dot, _mm512_set1_epi32(0xFFFF))`) and compares against zero (`_mm512_cmpeq_epi32_mask`).
  5. If `mask != 0xFFFF` (`[[unlikely]]`), triggers **Topological Vaporization**: overwrites all 64 bytes of `this` with zero (`_mm512_store_si512(..., _mm512_setzero_si512())`) and returns `false`. Otherwise returns `true`.
- **Void Check (`is_void()`):**
  Loads `this` with `_mm512_load_si512` and returns `true` iff all 16 32-bit lanes equal zero (`== 0xFFFF`).
- **Concurrency:** Not internally synchronized; intended for single-owner or synchronized handoff across pipeline stages.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {

    template <typename T>
    class alignas(64) sovereign_signal {
    public:
        constexpr sovereign_signal() noexcept;
        explicit sovereign_signal(const T& data) noexcept;

        SLAB_FORCE_INLINE void seal(uint64_t lsn) noexcept;
        SLAB_FORCE_INLINE bool validate_and_vaporize() noexcept;
        SLAB_FORCE_INLINE bool is_void() const noexcept;

        SLAB_FORCE_INLINE const T& payload() const noexcept;
        SLAB_FORCE_INLINE T& payload() noexcept;
    };

} // namespace slabflux::compute
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
