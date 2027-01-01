# SlabFlux Sys: PPS Latch ([`slabflux/sys/pps_latch.hpp`](../../../include/slabflux/sys/pps_latch.hpp))

## Background & Purpose
- **Why It Exists:** Standard OS clocks (`CLOCK_REALTIME`, `CLOCK_MONOTONIC`) drift relative to external hardware time references and suffer variable syscall and scheduling latency when queried naively. Reading the system clock and a PTP Hardware Clock (PHC) in separate calls introduces asymmetric read jitter between the two timestamps.
- **What It Is For & Where It Fits:** `pps_latch` samples paired system-and-PHC timestamps from `/dev/ptp0` via the `PTP_SYS_OFFSET_EXTENDED` `ioctl` (`[sys_pre, phc, sys_post]` triplets) and returns the middle sample's timestamps in nanoseconds (`pps_calibration`). In SlabFlux's time-synchronization pipeline, it acts as the upstream hardware sampling source that feeds calibration measurements into `slabflux::sys::clock_mapper` (`ptp_clock_mapper.hpp`). Use it on a single control or calibration thread whenever periodic hardware-to-host clock re-anchoring is required.

## 1. Architectural Overview
The `pps_latch` class in namespace `slabflux::sys` provides hardware Precision Time Protocol (PTP) clock latching and system-to-PHC (PTP Hardware Clock) offset sampling via the Linux `/dev/ptp0` character device and the `PTP_SYS_OFFSET_EXTENDED` `ioctl`.

It correlates host system timestamps with PTP hardware clock timestamps so higher layers can calibrate local clocks against a hardware time reference.

## 2. Data Structures, Memory Layout & Alignment
`pps_latch.hpp` defines local ABI-compatible Linux PTP structures and a calibration result struct:

- `struct ptp_clock_time`:
  - `int64_t sec`
  - `uint32_t nsec`
  - `uint32_t reserved`
- `struct ptp_sys_offset_extended`:
  - `uint32_t n_samples`
  - `uint32_t reserved[3]`
  - `ptp_clock_time ts[25][3]` (up to 25 triplets of `[sys_pre, phc, sys_post]`)
- `PTP_SYS_OFFSET_EXTENDED`: Defined as `_IOWR('=', 9, struct ptp_sys_offset_extended)` if not already provided by system headers.
- `struct pps_calibration`:
  - `uint64_t tsc_at_pulse`
  - `uint64_t ptp_ns_at_pulse`
- `class pps_latch`:
  - Private member `int ptp_fd_{-1}`: File descriptor for `/dev/ptp0`.

## 3. Algorithms, Concurrency & Invariants
1. **Lazy Device Open & RAII Cleanup:**
   - `ptp_fd_` starts at `-1` and is opened lazily on the first `capture_pulse()` call via `open("/dev/ptp0", O_RDWR)`.
   - `~pps_latch()` closes `ptp_fd_` if `ptp_fd_ >= 0`.
2. **Extended Offset Sampling (`capture_pulse()`):**
   - Sets `prec.n_samples = 5` and issues `::ioctl(ptp_fd_, PTP_SYS_OFFSET_EXTENDED, &prec)`.
   - On success (`== 0`), selects the middle sample (`ts[2]`) and converts `ts[2][0]` and `ts[2][1]` to nanoseconds using `ptp_to_ns()` (`sec * 1'000'000'000ULL + nsec`), returning `{ ptp_to_ns(prec.ts[2][0]), ptp_to_ns(prec.ts[2][1]) }`.
   - If `/dev/ptp0` cannot be opened or the `ioctl` fails, returns `{ 0, 0 }` (`noexcept`).

`pps_latch` is not thread-safe for concurrent `capture_pulse()` calls on the same instance due to unguarded lazy initialization of `ptp_fd_`.

## 4. Public API & Signatures
- `struct ptp_clock_time`
- `struct ptp_sys_offset_extended`
- `struct pps_calibration`
- `pps_latch::~pps_latch()`: Closes `/dev/ptp0` if open.
- `pps_calibration pps_latch::capture_pulse() noexcept`: Samples 5 extended PTP system offset triplets from `/dev/ptp0` and returns the middle sample's timestamps in nanoseconds, or `{0, 0}` on failure.
