# Foundation: Transport Serialization

## 1. Theoretical & Hardware Foundation
Financial exchange protocols split between ASCII tag-value framing (FIX) and fixed-offset big-endian binary framing (ITCH/OUCH). Minimizing wire-to-domain latency requires bounds-checked, zero-allocation codecs:

- **Zero-Copy `std::string_view` & `std::span` Framing**: Parsing directly over contiguous input spans avoids intermediate `std::string` allocations while enforcing explicit buffer-length checks before every read or write.
- **Big-Endian Wire Conversion**: Binary exchange protocols (ITCH 5.0 and OUCH 4.2) encode multi-byte integers in network byte order; reading via `std::memcpy` into aligned locals and converting with `core::endian::network_to_host32` / `network_to_host64` (and `host_to_network32` on egress) avoids unaligned-pointer UB.
- **Protocol Integrity Checks**: FIX messages are validated with the standard modulo-256 checksum over all bytes preceding tag `10=` (`CheckSum`) and `SOH` (`0x01`) delimiters; OUCH messages are encoded into fixed 49-byte (`'O'`) and 19-byte (`'X'`) frames.

## 2. Grounding in Codebase
- [`include/slabflux/hft/fix_codec.hpp`](../../../include/slabflux/hft/fix_codec.hpp):
  - `FIX_SOH`, `fix_field`, `fix_view`, `fix_checksum(std::span<const uint8_t>)`, `decode_fix(std::string_view, fix_view&)`, and `encode_fix_new_order_single(...)` (FIX 4.4 `35=D` with `BodyLength(9)` and `CheckSum(10)`).
- [`include/slabflux/hft/itch_ouch_codec.hpp`](../../../include/slabflux/hft/itch_ouch_codec.hpp):
  - `decode_itch(std::span<const uint8_t>, itch_event&)` supporting `'A'` (36 B), `'E'` (31 B), `'X'` (23 B), and `'D'` (19 B).
  - `encode_ouch_enter(const ouch_enter_order&, std::span<uint8_t>)` (49 B `'O'` frame) and `encode_ouch_cancel(const char token[14], uint32_t new_shares, std::span<uint8_t>)` (19 B `'X'` frame).
- [`include/slabflux/hft/drop_copy_ledger.hpp`](../../../include/slabflux/hft/drop_copy_ledger.hpp):
  - 64-byte `audit_record` and `drop_copy_ledger<Capacity>` for post-decode/post-risk audit persistence.
- [`include/slabflux/hft/cognitive_synapse.hpp`](../../../include/slabflux/hft/cognitive_synapse.hpp):
  - Legacy `#if defined(SLABFLUX_ENABLE_LEGACY)` reactor prototype.

## 3. References
1. **Feldman, A., et al.** (2020). *SIMD-accelerated data processing*. IEEE. (High-throughput serialization and parsing techniques).
