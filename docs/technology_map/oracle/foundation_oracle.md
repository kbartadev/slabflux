# Foundation: State Oracle

**Header:** [`include/slabflux/oracle/oracle.hpp`](../../../include/slabflux/oracle/oracle.hpp)

## 1. Theoretical & Hardware Foundation
Distributed deterministic state machines require that asynchronous, jittery external inputs be converted into totally ordered, integrity-checked events before entering the cluster's replication log:
- **Hardware Arrival Timestamping & Fixed-Size Framing:** `external_event` pairs a 64-bit hardware arrival pulse (`wire_ts`), a 32-bit payload checksum (`payload_crc`), and a fixed 512-byte inline payload buffer (`std::byte data[512]`). Fixed-size inline storage avoids dynamic allocation on the ingress path and bounds per-event memory footprint.
- **Notarization & Fabric Multicast:** `global_oracle::notarize_and_multicast` defines the ingress boundary where an external event is intended to be assigned a global Log Sequence Number (LSN), multicast across the cluster fabric (documented as using RDMA Write-with-Immediate), and confirmed across `N+1` nodes. In the current header, `notarize_and_multicast` is an interface scaffold with commented implementation steps.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/oracle/oracle.hpp`](../../../include/slabflux/oracle/oracle.hpp)
- **Dependencies:** [`include/slabflux/platform/fabric.hpp`](../../../include/slabflux/platform/fabric.hpp).
- **Verified Symbols & Invariants:**
  - `slabflux::oracle::external_event` — POD-like struct containing `uint64_t wire_ts`, `uint32_t payload_crc`, and `std::byte data[512]`.
  - `slabflux::oracle::global_oracle::notarize_and_multicast(const external_event& raw_e)` — public member function stubbed with commented steps (1. Assign Global LSN, 2. Multicast to Fabric, 3. Confirm delivery across N+1 nodes).

## 3. References
1. **McKenney, P. E.** (1998). *Read-Copy Update*. (Lock-free data structure synchronization).
