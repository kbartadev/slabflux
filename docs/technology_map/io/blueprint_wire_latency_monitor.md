# Blueprint: wire_latency_monitor.hpp

**Header:** [`include/slabflux/io/wire_latency_monitor.hpp`](../../../include/slabflux/io/wire_latency_monitor.hpp)

## 1. Architectural Role
`slabflux::io` wire-to-host timestamping utilities for extracting NIC hardware timestamps (`SCM_TIMESTAMPING`) from `struct msghdr` ancillary control messages (`cmsghdr`) and representing wire-vs-host latency deltas.

## 2. Core Components & API Quick-Reference
- **`struct latency_report`:**
  ```cpp
  struct latency_report {
      uint64_t wire_ts_ns;
      uint64_t host_ts_ns;
      uint64_t delta_ns;
  };
  ```
- **`inline uint64_t get_hardware_timestamp(struct msghdr* msg) noexcept`:**
  Iterates `CMSG_FIRSTHDR(msg)` / `CMSG_NXTHDR(msg, cmsg)` looking for `cmsg_level == SOL_SOCKET && cmsg_type == SCM_TIMESTAMPING`. Interprets `CMSG_DATA(cmsg)` as `struct timespec*` and converts `ts[2]` (Hardware RAW timestamp, per `linux/net_tstamp.h`) to nanoseconds:
  `ts[2].tv_sec * 1000000000ULL + ts[2].tv_nsec`. Returns `0` if no matching control message is present.

## 3. Integration & Constraints
- **Socket Configuration:** The caller must configure `SO_TIMESTAMPING` (including raw hardware timestamping) on the socket so the kernel populates `SCM_TIMESTAMPING` with `ts[2]` in `struct msghdr`.
- **Zero-Allocation Hot Path:** `get_hardware_timestamp` performs only pointer iteration over `msg->msg_control` with no dynamic allocations and is `noexcept`.
- **Header:** [`include/slabflux/io/wire_latency_monitor.hpp`](../../../include/slabflux/io/wire_latency_monitor.hpp)
- **Dependencies:** `<sys/socket.h>`, `<linux/net_tstamp.h>`, `<cstdint>`, `<ctime>`
