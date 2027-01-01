# SlabFlux Sys: ECC Monitor ([`slabflux/sys/ecc_monitor.hpp`](../../../include/slabflux/sys/ecc_monitor.hpp))

## Background & Purpose
- **Why It Exists:** Polling Linux EDAC `sysfs` files for memory error counts involves path lookups, text parsing, and multiple kernel VFS syscalls, which are too slow and allocation-prone for low-overhead hardware health checks. Meanwhile, silent bursts of Correctable ECC Errors (CE) often precede uncorrectable DIMM failures and state corruption.
- **What It Is For & Where It Fits:** `ecc_monitor` reads x86 Machine Check Architecture (MCA) status registers (`IA32_MCi_STATUS` for banks `0..4`) directly via `::pread` on `/dev/cpu/0/msr`, captures a startup baseline, and flags hardware degradation (`is_hardware_reliable()`) when new correctable errors reach 5 or more (degrading gracefully if MSR access is unavailable). It sits in the system hardware-integrity layer to detect failing memory before uncorrectable faults occur. Use it in health-monitoring or pre-flight/periodic hardware reliability checks on x86 Linux hosts.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`ecc_monitor` provides hardware-level memory integrity monitoring by bypassing Linux EDAC `sysfs` polling and reading x86 Machine Check Architecture (MCA) Model-Specific Registers (MSRs) directly from `/dev/cpu/0/msr`. It establishes a baseline of Correctable Errors (CE) at construction and detects active hardware degradation when new correctable errors accumulate above a fixed threshold.

## 2. Data Structures, Memory Layout & Alignment
### `class ecc_monitor`
- `int fd_{-1};` — File descriptor for `/dev/cpu/0/msr` opened with `O_RDONLY | O_CLOEXEC`.
- `uint64_t baseline_errors_{0};` — Initial correctable error count captured at construction.

## 3. Algorithms, Concurrency & Invariants
### Direct MCA MSR Polling
`read_count()` scans the first 5 MCA banks (`bank = 0` to `4`) using `::pread` at MSR offset `0x401 + (bank * 4)` (`IA32_MCi_STATUS`):
1. Verifies bit 63 (`VAL`, valid status) is set: `(status & (1ULL << 63))`.
2. Verifies bit 61 (`UC`, uncorrected error) is clear: `!(status & (1ULL << 61))`, isolating Correctable Errors (CE).
3. Extracts the 15-bit Corrected Error Count from bits `[52:38]` via `(status >> 38) & 0x7FFF` and accumulates it into `total_ce`.

### Reliability Threshold & Graceful Degradation
- **Threshold**: `is_hardware_reliable()` returns `(read_count() - baseline_errors_) < 5`.
- **Fallback**: If `/dev/cpu/0/msr` cannot be opened (`fd_ == -1`, marked `SL_EXPECT_FALSE`), `is_hardware_reliable()` returns `true` so systems without MSR access or elevated privileges do not falsely trip hardware failure checks.
- **Lifecycle**: `~ecc_monitor() noexcept` closes `fd_` if valid (`fd_ != -1`).

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    class ecc_monitor {
    public:
        ecc_monitor() noexcept;
        ~ecc_monitor() noexcept;

        SLAB_FORCE_INLINE bool is_hardware_reliable() noexcept;
    };
}
```
- `ecc_monitor() noexcept` — Opens `/dev/cpu/0/msr` and records `baseline_errors_`.
- `~ecc_monitor() noexcept` — Closes the MSR file descriptor if open.
- `is_hardware_reliable() noexcept` — Returns `true` if `fd_ == -1` or fewer than 5 new correctable ECC errors have occurred since construction.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
