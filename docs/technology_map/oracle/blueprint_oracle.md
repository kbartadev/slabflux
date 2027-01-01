# Blueprint: State Oracle

**Header:** [`include/slabflux/oracle/oracle.hpp`](../../../include/slabflux/oracle/oracle.hpp)

## 1. Architectural Role
`oracle.hpp` defines the deterministic external-event ingress interface in `slabflux::oracle`. It wraps raw external inputs in a hardware-timestamped `external_event` envelope and provides `global_oracle` to notarize and multicast those events across cluster nodes.

## 2. Core Components & API Quick-Reference
- **`struct external_event`** (`namespace slabflux::oracle`):
  - `uint64_t wire_ts` — Hardware timestamp pulse recorded at arrival.
  - `uint32_t payload_crc` — Payload integrity CRC.
  - `std::byte data[512]` — Fixed 512-byte raw payload buffer.
- **`class global_oracle`** (`namespace slabflux::oracle`):
  - `void notarize_and_multicast(const external_event& raw_e)` — Entry point intended to assign a global LSN, multicast to the fabric (documented as RDMA Write-with-Immediate), and confirm delivery across `N+1` nodes. Currently a stubbed interface.

## 3. Integration & Constraints
- **Dependencies:** Includes [`include/slabflux/platform/fabric.hpp`](../../../include/slabflux/platform/fabric.hpp).
- **Implementation Status:** `global_oracle::notarize_and_multicast` is currently a skeleton method with inline design comments; callers should not rely on it for live RDMA or LSN assignment without implementing the body.
- **Related Files:**
  - Header: [`include/slabflux/oracle/oracle.hpp`](../../../include/slabflux/oracle/oracle.hpp)
  - Sibling & Foundation Docs: [`foundation_oracle.md`](foundation_oracle.md), [`oracle.index.md`](oracle.index.md), [`fabric.md`](../platform/fabric.md)
