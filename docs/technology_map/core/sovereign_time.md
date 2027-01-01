# SlabFlux Core: Sovereign Time (`sovereign_time.hpp`)

## 1. Architectural Overview
Standard operating system wall clocks (`CLOCK_REALTIME`) suffer from syscall overhead, NTP backward jumps and drift, leap-second smearing, and context-switch jitter. Meanwhile, naive shared sequence counters protected by mutexes or unpadded atomics introduce lock contention and cache-line bouncing (false sharing) across cores.

To provide a deterministic, monotonically increasing timeline without locks or syscalls, `slabflux::sys::hlc_clock` (defined in [`hlc_clock.hpp`](../../../include/slabflux/sys/hlc_clock.hpp)) implements a wait-free, cache-line-isolated Hybrid Logical Clock (HLC). It packs a 48-bit physical nanosecond timestamp together with a 16-bit logical sequence into a single cache-line-aligned 64-bit atomic word (`hlc_t`), serving multi-core SlabFlux subsystems whenever events, frames, or state transitions require concurrent, globally orderable, strictly monotonic timestamps.

## 2. Data Structures, Memory Layout & Alignment
- `using hlc_t = uint64_t`: Packed 64-bit HLC timestamp.
  - Bits `[63:16]` (48 bits): Physical PTP nanoseconds (covering up to ~8.9 years from epoch).
  - Bits `[15:0]` (16 bits): Logical sequence for intra-nanosecond or non-advancing physical clock events.
- `struct hlc_timestamp`: Unpacked HLC representation for deterministic ordering and brace-initialization in tests:
  - `uint64_t physical`: Physical timestamp component.
  - `uint16_t logical`: Logical sequence component.
  - `constexpr bool operator<(const hlc_timestamp& rhs) const noexcept`: Lexicographical comparison on `(physical, logical)`.
- `class hlc_clock`:
  - `alignas(64) std::atomic<uint64_t> state_{0}`: Single cache-line-isolated atomic state holding `[48-bit physical | 16-bit logical]`, preventing false sharing across cores.

## 3. Algorithms, Concurrency & Invariants
- **Wait-Free / Lock-Free CAS Loop (`sample`)**:
  1. Truncates `physical_ns` to 48 bits (`physical_ns & 0x0000FFFFFFFFFFFFULL`).
  2. Loads `state_` with `std::memory_order_acquire`.
  3. Extracts `last_phys = current >> 16`.
  4. **Physical Advance** (`SL_EXPECT_TRUE(p_truncated > last_phys)`): Sets `next = (p_truncated << 16)` (logical sequence resets to `0`).
  5. **Non-Linear Clock Drift Infusion** (`p_truncated <= last_phys`): Retains `last_phys` and advances the 16-bit logical sequence using a deterministic 16-bit Galois LFSR stride (`0xB400u` feedback polynomial) rather than a linear `+1` increment:
     - `seq = current & 0xFFFF`
     - `lfsr_stride = (seq == 0) ? 1 : ((seq >> 1) ^ (-(seq & 1u) & 0xB400u))`
     - `next = (last_phys << 16) | (lfsr_stride & 0xFFFF)`
  6. Attempts `state_.compare_exchange_weak(current, next, std::memory_order_acq_rel, std::memory_order_acquire)`. On contention/failure, executes `_mm_pause()` to yield the pipeline and reduce L3 interconnect pressure before retrying.
- **Physical Extraction**: `to_ns(hlc_t t)` shifts right by 16 bits (`t >> 16`) to recover the 48-bit physical nanosecond value.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    struct hlc_timestamp {
        uint64_t physical;
        uint16_t logical;
        constexpr bool operator<(const hlc_timestamp& rhs) const noexcept;
    };

    using hlc_t = uint64_t;

    class hlc_clock {
    public:
        SLAB_FORCE_INLINE hlc_t sample(uint64_t physical_ns) noexcept;
        static SLAB_FORCE_INLINE uint64_t to_ns(hlc_t t) noexcept;
    };
}
```
- `hlc_t sample(uint64_t physical_ns) noexcept`: Concurrently generates a monotonic 64-bit packed HLC word from the provided hardware PTP nanosecond timestamp.
- `static uint64_t to_ns(hlc_t t) noexcept`: Extracts the 48-bit physical nanosecond component from a packed `hlc_t`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
