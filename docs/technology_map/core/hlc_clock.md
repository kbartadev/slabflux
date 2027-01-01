# SlabFlux Core: Hybrid Logical Clock ([`hlc_clock.hpp`](../../../include/slabflux/sys/hlc_clock.hpp))

## 1. Architectural Overview
Raw PTP or wall-clock readings can stall within the same nanosecond under bursty event rates or step backward on clock adjustments, while guarding a software sequence counter with a mutex introduces lock contention and kernel traps on the hot path. To provide strictly monotonic, globally orderable 64-bit timestamps without kernel traps or mutexes, `hlc_clock` in `slabflux::sys` implements a concurrent, wait-free/lock-free Hybrid Logical Clock (HLC) generator. It packs a 48-bit physical PTP nanosecond timestamp and a 16-bit logical LFSR sequence into a single 64-bit atomic word (`hlc_t`), allowing multiple threads to concurrently call `sample(physical_ns)` on a shared `hlc_clock` instance via a cache-line-isolated atomic CAS loop for event stamping, journaling, and deterministic cross-core ordering.

## 2. Data Structures, Memory Layout & Alignment
- **`using hlc_t = uint64_t`**:
  Packed 64-bit HLC timestamp word:
  - Bits `[63:16]` (upper 48 bits): Physical PTP nanoseconds (masked to `0x0000FFFFFFFFFFFFULL`, supporting up to ~8.9 years from epoch).
  - Bits `[15:0]` (lower 16 bits): Logical sequence for intra-nanosecond or non-advancing physical time events.
- **`struct hlc_timestamp`**:
  Unpacked high-resolution HLC representation enabling deterministic ordering and brace-initialization in tests:
  - `uint64_t physical`
  - `uint16_t logical`
  - `constexpr bool operator<(const hlc_timestamp& rhs) const noexcept`: Lexicographical comparison on `(physical, logical)`.
- **`class hlc_clock`**:
  - `alignas(64) std::atomic<uint64_t> state_{0}`: Single cache-line-aligned 64-bit atomic word packing `[48-bit physical | 16-bit logical]` to eliminate false sharing across cores.

## 3. Algorithms, Concurrency & Invariants
- **Physical Time Truncation:** `physical_ns` is masked to 48 bits (`p_truncated = physical_ns & 0x0000FFFFFFFFFFFFULL`).
- **CAS Loop & Memory Orderings:**
  1. Initial load: `state_.load(std::memory_order_acquire)`.
  2. Extracts `last_phys = current >> 16`.
  3. **Forward physical time (`SL_EXPECT_TRUE(p_truncated > last_phys)`):** Sets `next = (p_truncated << 16)` (resets logical bits `[15:0]` to `0`).
  4. **Same or regressed physical time (`p_truncated <= last_phys`):** Preserves `last_phys` and computes a non-linear Galois LFSR stride on the lower 16-bit `seq = current & 0xFFFF`:
     - `lfsr_stride = (seq == 0) ? 1 : ((seq >> 1) ^ (-(seq & 1u) & 0xB400u))`
     - `next = (last_phys << 16) | (lfsr_stride & 0xFFFF)`
  5. **Commit:** `state_.compare_exchange_weak(current, next, std::memory_order_acq_rel, std::memory_order_acquire)`.
  6. **Contention Backoff:** On CAS failure, invokes `_mm_pause()` to yield the CPU pipeline and reduce L3 interconnect contention.
- **Note on LFSR Sequence:** Because the logical component uses a 16-bit Galois LFSR (`0xB400u` polynomial) rather than linear `+1` increments, intra-nanosecond sequence values are deterministic and unique within the LFSR period rather than numerically sequential.

## 4. Public API & Signatures
- `struct hlc_timestamp`:
  - `constexpr bool operator<(const hlc_timestamp& rhs) const noexcept`
- `using hlc_t = uint64_t`
- `class hlc_clock`:
  - `SLAB_FORCE_INLINE hlc_t sample(uint64_t physical_ns) noexcept` — Generates a monotonic, concurrently orderable packed 64-bit HLC word from `physical_ns`.
  - `static SLAB_FORCE_INLINE uint64_t to_ns(hlc_t t) noexcept` — Extracts the 48-bit physical nanosecond component (`t >> 16`).

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
