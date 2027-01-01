# SlabFlux Sys: SMI Monitor ([`smi_monitor.hpp`](../../../include/slabflux/sys/smi_monitor.hpp))

## 1. Architectural Overview
Namespace: `slabflux::sys`

System Management Interrupts (SMIs) are hardware-level interrupts that preempt the entire CPU—bypassing the OS kernel entirely—to execute motherboard firmware tasks such as thermal regulation or ECC memory scrubbing. An SMI can stall a CPU core for 100+ microseconds without OS scheduling visibility, which is lethal in a deterministic execution environment. Polling `/dev/cpu/<cpu>/msr` with `open()`, `pread()`, and `close()` on every hot-path iteration, however, would itself introduce unacceptable syscall and kernel-transition overhead.

`smi_monitor` provides a low-overhead hardware stall telemetry interface on Intel CPUs by opening the per-CPU Linux MSR device (`/dev/cpu/<cpu>/msr`) once at thread ignition (after verifying `"GenuineIntel"` via `__get_cpuid`) and reading `MSR_SMI_COUNT` (`0x34`) on a TSC-throttled cadence (`SMI_POLL_INTERVAL_CYCLES = 3'000'000ULL`). By opening the file descriptor in the constructor and rate-limiting `pread` syscalls with `__rdtsc()`, hot-path polling avoids per-call open/close overhead and kernel transition tax. It is intended for per-core, thread-local ownership on pinned deterministic threads so telemetry and latency-audit subsystems can attribute unexpected latency spikes to firmware SMIs.

## 2. Data Structures, Memory Layout & Alignment

### `class smi_monitor`
Non-aligned stateful monitor class owning a single MSR file descriptor and TSC-throttled cache fields:

| Member | Type | Default / Value | Description |
| :--- | :--- | :--- | :--- |
| `fd_` | `int` | `-1` | Read-only file descriptor to `/dev/cpu/<cpu>/msr` (`O_RDONLY \| O_CLOEXEC`), or `-1` if unsupported/unopened. |
| `cached_smi_` | `mutable uint64_t` | `0` | Last successfully read `MSR_SMI_COUNT` (`0x34`) value. |
| `last_check_tsc_` | `mutable uint64_t` | `0` | `__rdtsc()` timestamp of the last MSR `pread` attempt. |
| `SMI_POLL_INTERVAL_CYCLES` | `static constexpr uint64_t` | `3'000'000ULL` | Minimum TSC cycle interval between MSR reads (~1 ms at 3 GHz). |

## 3. Algorithms, Concurrency & Invariants
- **Ignition-Time Capability & MSR Discovery**:
  - Assumes the calling thread is already pinned to its sovereign core (`::sched_getcpu()`).
  - Executes `__get_cpuid(0, &eax, &ebx, &ecx, &edx)` and checks for the exact `"GenuineIntel"` vendor signature (`ebx == 0x756e6547`, `ecx == 0x6c65746e`, `edx == 0x49656e69`) before touching `/dev/cpu/<cpu>/msr`. This prevents illegal or unsupported `MSR_SMI_COUNT` (`0x34`) accesses on non-Intel silicon.
  - Opens `/dev/cpu/<cpu>/msr` with `O_RDONLY | O_CLOEXEC`; the destructor closes `fd_` if `fd_ != -1`.
- **TSC-Throttled Hot-Path Polling (`get_smi_count()`)**:
  - Fast-returns `0` if `SL_EXPECT_FALSE(fd_ == -1)`.
  - Reads `now = __rdtsc()`. If `SL_EXPECT_TRUE(now - last_check_tsc_ < SMI_POLL_INTERVAL_CYCLES)`, returns `cached_smi_` without issuing a syscall.
  - Otherwise updates `last_check_tsc_ = now` and calls `::pread(fd_, &val, sizeof(val), 0x34)`. If `sizeof(val)` bytes are read, updates `cached_smi_ = val`; otherwise retains the previous `cached_smi_`.
- **Concurrency & Thread Safety**:
  - Designed for thread-local / single-core-pinned ownership. `cached_smi_` and `last_check_tsc_` are `mutable` non-atomic fields, so concurrent calls to `get_smi_count()` on the same instance from multiple threads are not thread-safe.
  - Opening `/dev/cpu/<cpu>/msr` requires appropriate privileges (`CAP_SYS_RAWIO` / root); if `::open` fails, `fd_` remains `-1` and `is_supported()` returns `false`.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

class smi_monitor {
public:
    smi_monitor() noexcept;
    ~smi_monitor() noexcept;

    [[nodiscard]] inline bool is_supported() const noexcept;
    SLAB_FORCE_INLINE uint64_t get_smi_count() const noexcept;
};

} // namespace slabflux::sys
```
- **`smi_monitor() noexcept`**: Queries CPUID leaf 0 for `"GenuineIntel"` and, if matched, opens `/dev/cpu/<cpu>/msr` for the current core (`::sched_getcpu()`) with `O_RDONLY | O_CLOEXEC`.
- **`~smi_monitor() noexcept`**: Closes `fd_` if `fd_ != -1`.
- **`is_supported() const noexcept`**: Returns `true` if `fd_ != -1` (hardware MSR interface was opened successfully).
- **`get_smi_count() const noexcept`**: Marked `SLAB_FORCE_INLINE`. Returns `0` when unsupported, `cached_smi_` when within `SMI_POLL_INTERVAL_CYCLES` of `last_check_tsc_`, or the refreshed `MSR_SMI_COUNT` (`0x34`) value via `::pread`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — provides `SLAB_FORCE_INLINE`, `SL_EXPECT_TRUE`, and `SL_EXPECT_FALSE`.
