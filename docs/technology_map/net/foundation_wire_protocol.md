# Foundation: wire_protocol.hpp

**Header:** [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)

## 1. Theoretical & Hardware Foundation
- **Packed Binary Framing:** `wire_header` uses `#pragma pack(push, 2)` to eliminate compiler-inserted struct padding between the 2-byte `type_id` and 4-byte `payload_len`, yielding a compact 6-byte wire header without serialization overhead.
- **MTU-Bounded Inline Payloads:** Both `raw_tcp_frame` and `raw_egress_packet` embed a fixed `1460`-byte payload array inline—matching the standard 1500-byte Ethernet MTU minus 20-byte IPv4 and 20-byte TCP headers—eliminating pointer chasing and per-packet heap allocation.
- **Cache-Line Alignment & Demuxer Type Identifiers:** Aligning `raw_tcp_frame` and `raw_egress_packet` to 64 bytes (`alignas(64)`) prevents false sharing across ring slots and aligns buffer transfers. Compile-time `ID` constants (`0x0A11` and `0x0E64`) allow type-safe static demultiplexing.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::transport::wire_header` (`#pragma pack(push, 2)`): `uint16_t type_id`, `uint32_t payload_len`.
  - `slabflux::transport::raw_tcp_frame` (`alignas(64)`): `static constexpr uint16_t ID = 0x0A11`, `uint32_t connection_id`, `uint16_t payload_length`, `char data[1460]`.
  - `slabflux::transport::egress_header`: `uint32_t connection_id`, `uint32_t frame_length`, `uint16_t type_id`, `uint16_t is_last`.
  - `slabflux::transport::raw_egress_packet` (`alignas(64)`): `static constexpr uint16_t ID = 0x0E64`, `egress_header header`, `char payload[1460]`.

## 3. References
1. **Ousterhout, J. K.** (1990). *Why aren't operating systems getting faster as fast as hardware?* USENIX. (Serialization and marshalling overheads).
2. **Feldman, A., et al.** (2020). *SIMD-accelerated data processing*. IEEE.
