# SlabFlux SYS: PTP Clock Mapper ([`slabflux/sys/ptp_clock_mapper.hpp`](../../../include/slabflux/sys/ptp_clock_mapper.hpp))

## Background & Purpose
- **Why It Exists:** Querying `/dev/ptp0` or `clock_gettime()` on every hot-path event incurs kernel-transition overhead, while guarding shared calibration parameters with a `std::mutex` introduces lock contention and priority-inversion jitter. Using floating-point arithmetic (`double`) to scale TSC cycles to nanoseconds also adds FPU register pressure on hot paths.
- **What It Is For & Where It Fits:** `clock_mapper` translates CPU Time Stamp Counter (TSC) cycles into absolute PTP nanoseconds using a wait-free, single-writer/multi-reader seqlock (`seq_`) and Q32.32 fixed-point 128-bit integer arithmetic (`__uint128_t`). Downstream hot-path readers call `to_absolute_ns()` without locks or syscalls, while a single upstream calibration writer (typically driven by `slabflux::sys::pps_latch`) periodically publishes updated `mapping_state` parameters via `update()`. Use it whenever hot-path code needs low-overhead, synchronized wall-clock timestamps from raw TSC reads.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`ptp_clock_mapper.hpp` provides high-frequency translation from CPU Time Stamp Counter (TSC) cycles to absolute Precision Time Protocol (PTP) nanoseconds. It implements a single-writer, multi-reader **Sequence Lock (seqlock)** over a 3-word calibration state block, enabling wait-free, FPU-free, and mutex-free timestamp translation on hot paths.

## 2. Data Structures & Memory Layout

### `struct mapping_state`
Holds the linear calibration parameters for converting TSC cycles to PTP nanoseconds:
- `uint64_t tsc_ref` — Reference TSC cycle count at calibration time.
- `uint64_t ptp_ns_ref` — Reference PTP hardware clock timestamp in nanoseconds.
- `uint64_t multiplier` — Q32.32 fixed-point scaling factor (`ns / cycle`).

Total size: 24 bytes (natural 8-byte alignment, no internal padding).

### `class clock_mapper`
Encapsulates the sequence counter and calibration state:
- `alignas(64) std::atomic<uint32_t> seq_{ 0 }` — 64-byte cache-line-aligned sequence counter. Even values indicate a consistent state; odd values indicate a write in progress.
- `mapping_state state_{ 0, 0, 0 }` — Calibration state block following `seq_`.

Because `seq_` is `alignas(64)`, `clock_mapper` is aligned to a 64-byte cache-line boundary, with `seq_` and `state_` co-located in the same 64-byte cache line.

## 3. Algorithms & Invariants

### Wait-Free Sequence Reader (`to_absolute_ns`)
1. **Acquire Sequence**: Loads `s1 = seq_.load(std::memory_order_acquire)`. If `s1 & 1` is non-zero (checked with `SL_UNLIKELY`), a writer is active; the reader issues `_mm_pause()` to yield the pipeline and retries.
2. **Speculative State Read**: Copies `tsc_ref`, `ptp_ns_ref`, and `multiplier` into local registers.
3. **Consistency Check**: Loads `s2 = seq_.load(std::memory_order_acquire)`. If `s1 != s2` (checked with `SL_UNLIKELY`), a concurrent update occurred during the read; the reader issues `_mm_pause()` and retries.
4. **Fixed-Point Scaling**: Computes `delta = tsc_cycles - t_ref` and evaluates:
   `p_ref + static_cast<uint64_t>((static_cast<__uint128_t>(delta) * mult) >> 32)`
   Using 128-bit integer arithmetic avoids floating-point register pressure and preserves precision across Q32.32 multiplication.

### Single-Writer Publisher (`update`)
1. Loads `s = seq_.load(std::memory_order_relaxed)` and stores `s + 1` with `std::memory_order_release` (marking the sequence odd).
2. Issues a compiler memory barrier (`asm volatile("" ::: "memory")`).
3. Writes `tsc_ref`, `ptp_ns_ref`, and `multiplier` into `state_`.
4. Issues a second compiler memory barrier (`asm volatile("" ::: "memory")`).
5. Stores `s + 2` with `std::memory_order_release` (marking the sequence even).

**Invariants**:
- `update()` assumes a **single writer**; concurrent calls to `update()` would race on the non-atomic read-modify-increment of `seq_`.
- `tsc_cycles` passed to `to_absolute_ns()` is expected to be `>= t_ref` (unsigned subtraction).

## 4. Public API

```cpp
namespace slabflux::sys {

    struct mapping_state {
        uint64_t tsc_ref;
        uint64_t ptp_ns_ref;
        uint64_t multiplier; // Q32.32 fixed point
    };

    class clock_mapper {
    public:
        SLAB_FORCE_INLINE uint64_t to_absolute_ns(uint64_t tsc_cycles) const noexcept;
        void update(uint64_t tsc_ref, uint64_t ptp_ns, uint64_t multiplier) noexcept;
    };

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — Provides `SLAB_FORCE_INLINE` and `SL_UNLIKELY`.
