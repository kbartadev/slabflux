# SlabFlux I/O: wire_latency_monitor ([`slabflux/io/wire_latency_monitor.hpp`](../../../include/slabflux/io/wire_latency_monitor.hpp))

## 1. Architectural Overview
Measuring network latency purely from user-space clocks (`clock_gettime` on `recv()`) conflates wire and NIC transit time with kernel-stack queuing and scheduling delays, while ad-hoc parsing of `msghdr` control messages invites heap allocation or pointer-arithmetic bugs on the hot path.

Within `slabflux::io`, this module provides the `latency_report` struct and an inline, `noexcept` `get_hardware_timestamp()` helper that extracts raw NIC hardware timestamps (`SCM_TIMESTAMPING`, `ts[2]`) directly from Linux `msghdr` ancillary data populated by the kernel networking stack. Operating with zero heap allocation, it is used by socket ingress/egress telemetry and latency-audit paths to separate wire-to-NIC arrival time from host observation time.

## 2. Data Structures, Memory Layout & Alignment

### `latency_report` Struct
```cpp
struct latency_report {
    uint64_t wire_ts_ns;
    uint64_t host_ts_ns;
    uint64_t delta_ns;
};
```
- `wire_ts_ns`: Hardware/wire-side timestamp in nanoseconds.
- `host_ts_ns`: Host-side observation timestamp in nanoseconds.
- `delta_ns`: Measured latency delta in nanoseconds.

## 3. Algorithms, Concurrency & Invariants
- **Hardware Timestamp Extraction (`get_hardware_timestamp`):**
  - Traverses the ancillary data chain of `msg` using `CMSG_FIRSTHDR(msg)` and `CMSG_NXTHDR(msg, cmsg)`.
  - Matches `cmsg->cmsg_level == SOL_SOCKET && cmsg->cmsg_type == SCM_TIMESTAMPING`.
  - Interprets `CMSG_DATA(cmsg)` as `struct timespec*` (`ts[0]` = software timestamp, `ts[1]` = hardware transformed, `ts[2]` = hardware raw) and converts `ts[2]` to nanoseconds: `static_cast<uint64_t>(ts[2].tv_sec) * 1000000000ULL + static_cast<uint64_t>(ts[2].tv_nsec)`.
  - Returns `0` if no `SCM_TIMESTAMPING` control message is present.

## 4. Public API & Signatures
- `struct latency_report`
- `inline uint64_t get_hardware_timestamp(struct msghdr* msg) noexcept`
