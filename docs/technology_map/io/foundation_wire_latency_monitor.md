# Foundation: wire_latency_monitor.hpp

**Header:** [`include/slabflux/io/wire_latency_monitor.hpp`](../../../include/slabflux/io/wire_latency_monitor.hpp)

## 1. Theoretical & Hardware Foundation

`wire_latency_monitor.hpp` provides the data structures and Linux socket ancillary-data parser required to capture NIC-level hardware timestamps for wire-to-host latency measurement:

- **Linux `SCM_TIMESTAMPING` Ancillary Data:** When a socket is configured with `SO_TIMESTAMPING`, the kernel attaches a `struct timespec[3]` array inside a `cmsghdr` control message (`cmsg_level == SOL_SOCKET`, `cmsg_type == SCM_TIMESTAMPING`) on received `msghdr` structures.
- **Hardware Raw Timestamp Extraction:** By kernel convention (`linux/net_tstamp.h`), `ts[0]` holds the software timestamp, `ts[1]` holds the system-clock-transformed hardware timestamp, and `ts[2]` holds the raw NIC hardware timestamp. `get_hardware_timestamp()` iterates the `CMSG_FIRSTHDR` / `CMSG_NXTHDR` chain, selects `ts[2]`, and converts `(tv_sec, tv_nsec)` into a 64-bit nanosecond count (`tv_sec * 1000000000ULL + tv_nsec`), returning `0` if no `SCM_TIMESTAMPING` control message is present.
- **Latency Report Record:** `latency_report` pairs `wire_ts_ns` and `host_ts_ns` with their computed `delta_ns` as plain `uint64_t` fields.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/wire_latency_monitor.hpp`](../../../include/slabflux/io/wire_latency_monitor.hpp)
- **Verified Symbols (`namespace slabflux::io`):**
  - `struct latency_report` — Contains `uint64_t wire_ts_ns`, `uint64_t host_ts_ns`, and `uint64_t delta_ns`.
  - `inline uint64_t get_hardware_timestamp(struct msghdr* msg) noexcept` — Scans `cmsghdr` entries for `SOL_SOCKET` / `SCM_TIMESTAMPING` and returns `ts[2]` in nanoseconds (or `0` when absent).

## 3. References

1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Software Developer's Manual*. (Invariant TSC `__rdtsc` behavior across CPU states).
2. **IEEE**. *IEEE 1588-2008 - Precision Clock Synchronization Protocol for Networked Measurement and Control Systems*. (PTP hardware timestamp correlation).
