# SlabFlux Compute: Reproducible Random ([`reproducible_random.hpp`](../../../include/slabflux/compute/reproducible_random.hpp))

## 1. Architectural Overview
Stochastic modeling and deterministic load balancing require high-throughput entropy that remains 100% bit-identical across journal replay and failover. Standard OS entropy sources (`/dev/urandom`, `std::random_device`) are non-deterministic across processes and replays, breaking bit-exact state reconstruction, while weak linear congruential generators exhibit poor statistical avalanche across adjacent seeds such as sequential Logical Sequence Numbers (LSNs). `reproducible_random.hpp` addresses this by implementing the **Orbital Cascade (OC-64)** PRNG in two deterministic variants: `deterministic_rng` (64-bit phase accumulator, $2^{64}$ period) and `long_entropy_rng` (128-bit phase accumulator, $2^{128}$ period). Seeded from an LSN with SplitMix-style avalanching (`mix_seed`) and 3 warmup cycles, both generators supply replayable pseudo-random numbers for stochastic modeling and deterministic load balancing.

- **Namespace:** `slabflux::compute`
- **Execution & Memory Model:** Both classes are value types with zero heap allocation, `constexpr` and `noexcept` throughout, and hot-path methods marked `SLAB_FORCE_INLINE`.

## 2. Data Structures, Memory Layout & Alignment

### `class long_entropy_rng`
128-bit extended-state OC-64 PRNG (minimum period $2^{128}$ via native 128-bit Weyl accumulation):
- `unsigned __int128 phi_;` — 128-bit Phase Accumulator (Extended Weyl sequence).
- `uint64_t theta_;` — 64-bit Turbulence Register.
- `static constexpr uint64_t K1 = 9817234650192837411ULL;` — Odd-parity constant coprime to $2^{64}$.
- `static constexpr uint64_t K2 = 3817465928173456789ULL;` — Odd-parity constant coprime to $2^{64}$.

### `class deterministic_rng`
Default 64-bit accumulator OC-64 PRNG (period $2^{64}$):
- `uint64_t phi_;` — 64-bit Phase Accumulator.
- `uint64_t theta_;` — 64-bit Turbulence Register.
- `static constexpr uint64_t K1 = 9817234650192837411ULL;`
- `static constexpr uint64_t K2 = 3817465928173456789ULL;`

## 3. Algorithms, Concurrency & Invariants
Both `long_entropy_rng` and `deterministic_rng` share the Orbital Cascade (OC-64) bijective transition and SplitMix-style seed avalanching:

- **Seed Avalanching (`mix_seed`):**
  Eliminates inter-stream correlation across adjacent Logical Sequence Numbers (LSNs) before state injection:
  1. `s ^= s >> 33; s *= 0xff51afd7ed558ccdULL;`
  2. `s ^= s >> 33; s *= 0xc4ceb9fe1a85ec53ULL;`
  3. `s ^= s >> 33;`
- **Construction & Warmup:**
  Given `lsn_seed`, computes `mixed_seed = mix_seed(lsn_seed)`, initializes `phi_` to `(mixed_seed * K1) + 1ULL` (cast to `unsigned __int128` in `long_entropy_rng`) and `theta_` to `mixed_seed ^ K2`, then pre-cycles `generate_64()` **3 times** to guarantee immediate avalanche from tick zero.
- **Step Function (`generate_64`):**
  1. Advance Phase Accumulator: `phi_ += K1;` (in `long_entropy_rng`, extracts `current_phi_64 = static_cast<uint64_t>(phi_)`).
  2. Entangle & Mutate Turbulence Register: `delta = theta_ ^ current_phi_64; theta_ = std::rotl(delta, 29) * K2;`.
  3. Output Permutation (Phase-Turbulence Fusion): `z1 = theta_ + std::rotr(current_phi_64, 19);`.
  4. Avalanche Shift: `z2 = z1 ^ (z1 >> 35);`.
  5. Non-linear Algebraic Expansion: `z3 = z2 * K1;`.
  6. Final Output Diffusion: `return z3 ^ (z3 >> 27);`.
- **32-bit Extraction (`next()`):** Returns `static_cast<uint32_t>(generate_64() >> 32)` to maximize statistical entropy in the 32-bit API.
- **Concurrency:** Not internally synchronized; each pipeline or thread should own its own RNG instance seeded deterministically from its LSN or stream ID.

## 4. Public API & Signatures

```cpp
namespace slabflux::compute {

    class long_entropy_rng {
    public:
        explicit constexpr long_entropy_rng(uint64_t lsn_seed) noexcept;
        SLAB_FORCE_INLINE constexpr uint32_t next() noexcept;
        SLAB_FORCE_INLINE constexpr uint64_t next64() noexcept;
    };

    class deterministic_rng {
    public:
        explicit constexpr deterministic_rng(uint64_t lsn_seed) noexcept;
        SLAB_FORCE_INLINE constexpr uint32_t next() noexcept;
        SLAB_FORCE_INLINE constexpr uint64_t next64() noexcept;
    };

} // namespace slabflux::compute
```

- `long_entropy_rng(uint64_t lsn_seed)` / `deterministic_rng(uint64_t lsn_seed)`: Deterministically seeds and pre-cycles the generator 3 times.
- `next()`: Returns the upper 32 bits of the next 64-bit OC-64 output.
- `next64()`: Returns the full 64-bit OC-64 output.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
