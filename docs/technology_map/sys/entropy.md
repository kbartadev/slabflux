# SlabFlux SYS: Entropy ([`slabflux/sys/entropy.hpp`](../../../include/slabflux/sys/entropy.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Standard C++ and OS entropy interfaces such as `std::random_device` or reading `/dev/urandom` / `getrandom(2)` cross the user-kernel boundary via syscalls and can block or contend on kernel entropy-pool locks when the pool is depleted. On latency-sensitive initialization or hot-path re-seeding paths, a blocking syscall introduces unpredictable tail latency and breaks zero-syscall isolation.
- **What It Is For & Where It Fits:** `entropy` provides a zero-syscall, non-blocking 64-bit hardware entropy source (`get_quantum_seed`) in `slabflux::sys`. It queries `isa_guard::detect().has_rdrand` to draw directly from the CPU's hardware TRNG (`_rdrand64_step`) fused with TSC cycle jitter and the physical APIC ID, falling back to a TSC and stack-address mix when `RDRAND` is unavailable or exhausted. Engineers should use `entropy::get_quantum_seed()` whenever a thread needs a fast, non-blocking 64-bit seed without kernel transitions.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`entropy` provides a zero-syscall, 64-bit hardware entropy source (`get_quantum_seed`) for seeding cryptographic and non-deterministic operations. It prioritizes hardware thermal-noise randomness via x86 `RDRAND` fused with CPU topology and cycle-timing jitter, and falls back to a TSC/stack-address mix when `RDRAND` is unavailable or exhausted.

## 2. Dependencies
- Standard/Intrinsic headers: `<immintrin.h>`, `<stdexcept>`, `<x86intrin.h>`, `<cpuid.h>`
- Internal dependencies:
  - [`slabflux/sys/isa_guard.hpp`](../../../include/slabflux/sys/isa_guard.hpp) (`isa_guard::detect().has_rdrand`)

## 3. Public API & Signatures

### `slabflux::sys::entropy`
```cpp
class entropy {
public:
    static inline uint64_t get_quantum_seed() noexcept;
};
```
- Stateless utility class; `sizeof(entropy) == 1`.

### `get_quantum_seed`
```cpp
static inline uint64_t get_quantum_seed() noexcept
```
- Returns a 64-bit seed without invoking OS blocking entropy interfaces (such as `std::random_device` / `/dev/urandom`).

## 4. Algorithms & Invariants

### Primary Path (Hardware TRNG via `RDRAND`)
1. Records an initial timestamp `jitter_start = __rdtsc()`.
2. Queries CPU feature availability via `isa_guard::detect().has_rdrand`.
3. Executes a mandatory 10-iteration retry loop (per Intel SDM guidance for concurrent hardware entropy pool underflow):
   - Calls `_rdrand64_step(&val)`.
   - On failure, issues `_mm_pause()` to yield pipeline resources before retrying.
4. On success, reads CPUID leaf `1` via `__get_cpuid(1, &eax, &ebx, &ecx, &edx)` to extract the physical APIC ID:
   ```cpp
   uint64_t apic_id = (ebx >> 24) & 0xFF;
   return static_cast<uint64_t>(val) ^ (__rdtsc() - jitter_start) ^ (apic_id << 32);
   ```
   This fuses the hardware TRNG value, execution-cycle jitter, and the 8-bit APIC ID.

### Fallback Path (Zero-Syscall Pseudo-Entropy)
If `has_rdrand` is false or all 10 `RDRAND` attempts fail:
```cpp
uint64_t seed = __rdtsc();
seed ^= reinterpret_cast<uint64_t>(&val);
return seed ^ 0x9E3779B97F4A7C15ULL;
```
Mixes the current TSC, the stack address of `val` (ASLR/stack-depth entropy), and the 64-bit golden-ratio constant `0x9E3779B97F4A7C15ULL`.
