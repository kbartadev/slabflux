# SlabFlux Sys: Entropy Anchor ([`slabflux/sys/entropy_anchor.hpp`](../../../include/slabflux/sys/entropy_anchor.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Standard PRNGs seeded from unsynchronized runtime clocks or unrecorded OS entropy draws cannot be reproduced during post-mortem debugging or deterministic state-machine replay. Conversely, hardcoding a fixed seed sacrifices uniqueness across independent engine runs.
- **What It Is For & Where It Fits:** `entropy_anchor` captures a single 64-bit physical random seed (`capture_hardware_seed()`) at engine ignition so that it can be persisted to the Journal and replayed deterministically. It uses `isa_guard::detect().has_rdrand` to prefer the hardware TRNG (`_rdrand64_step`), falling back to `std::random_device` only on CPUs without `RDRAND`. Engineers should call `entropy_anchor::capture_hardware_seed()` during startup/ignition rather than on the hot path, and contrast it with [`entropy.hpp`](../../../include/slabflux/sys/entropy.hpp) when a Journal-anchored ignition seed (with OS `std::random_device` fallback) is required over a zero-syscall hot-path seed.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`entropy_anchor` provides deterministic entropy seeding at engine ignition. It captures a 64-bit physical random seed using hardware True Random Number Generator (TRNG) instructions when supported by the CPU, falling back to `std::random_device` on legacy or restricted platforms. The captured seed is intended to be recorded in the Journal to enable deterministic replay.

## 2. Data Structures, Memory Layout & Alignment
### `class entropy_anchor`
Stateless utility class containing only the static `capture_hardware_seed()` method. No member fields, heap allocations, or alignment attributes are used.

## 3. Algorithms, Concurrency & Invariants
### Hardware TRNG with Software Fallback
`capture_hardware_seed()` executes the following selection:
1. **ISA Capability Check**: Queries `isa_guard::detect().has_rdrand` to determine whether the CPU supports the `RDRAND` instruction (Intel Ivy Bridge+ / 2012 and newer).
2. **Hardware Path**: If `has_rdrand` is `true`, loops `while (!_rdrand64_step(&seed));` until the hardware DRNG produces a valid 64-bit random value (retrying on transient entropy underflow) and returns `static_cast<uint64_t>(seed)`.
3. **Fallback Path**: If `has_rdrand` is `false`, instantiates `std::random_device rd` and packs two 32-bit draws into a 64-bit value: `(static_cast<uint64_t>(rd()) << 32) | rd()`.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    class entropy_anchor {
    public:
        static uint64_t capture_hardware_seed();
    };
}
```
- `capture_hardware_seed()` — Returns a 64-bit seed obtained via `_rdrand64_step` (when `isa_guard::detect().has_rdrand` is true) or `std::random_device` fallback.

## 5. Internal Dependencies
- [`slabflux/sys/isa_guard.hpp`](../../../include/slabflux/sys/isa_guard.hpp)
