# Blueprint: Transport Serialization

## 1. Architectural Role

The `hft` transport and codec layer provides zero-allocation, bounds-checked wire codecs and regulatory audit logging at the boundary between network I/O and the deterministic matching/execution pipeline:

- **Binary Exchange Protocols (`itch_ouch_codec.hpp`)**: Big-endian ITCH 5.0 market-data decoding and OUCH 4.2 order-entry/cancel encoding directly over caller-provided `std::span` buffers.
- **Text Exchange Protocols (`fix_codec.hpp`)**: Zero-copy FIX 4.2/4.4 `tag=value` parsing with strict SOH (`0x01`) framing and modulo-256 tag-10 checksum validation, plus FIX 4.4 `NewOrderSingle` (`35=D`) encoding.
- **Post-Trade / Drop-Copy Audit (`drop_copy_ledger.hpp`)**: Fixed-capacity, 64-byte cache-aligned circular ledger recording risk decisions and order metadata with FNV-1a integrity hashes.
- **Legacy Reactor Bridge (`cognitive_synapse.hpp`)**: Deprecated prototype (`SLABFLUX_ENABLE_LEGACY`) that previously bridged `BaseEngineRunner` to `io_uring` egress.

## 2. Core Components & API Quick-Reference

### `fix_codec.hpp` (`slabflux::hft`)
- `static constexpr char FIX_SOH = '\x01'`
- `struct fix_field { uint32_t tag; std::string_view value; }`
- `struct fix_view { std::string_view msg_type; std::string_view cl_ord_id; std::string_view symbol; char side; uint32_t order_qty; int64_t price_ticks; uint32_t checksum_ok; }`
- `uint8_t fix_checksum(std::span<const uint8_t> bytes) noexcept`: Modulo-256 sum over bytes preceding tag `10`.
- `bool decode_fix(std::string_view msg, fix_view& out) noexcept`: Parses tags `35`, `11`, `55`, `54`, `38`, `44`, and `10` (`msg.size() >= 16`); rejects malformed fields or tag-10 checksum mismatches.
- `std::size_t encode_fix_new_order_single(std::string_view sender, std::string_view target, uint32_t seq_num, std::string_view cl_ord_id, std::string_view symbol, char side, uint32_t qty, uint32_t price_cents, std::span<uint8_t> out) noexcept`: Encodes a `8=FIX.4.4` / `35=D` message with computed `BodyLength(9)` and `CheckSum(10)` using a 256-byte stack body buffer; returns written byte count or `0` on overflow.

### `itch_ouch_codec.hpp` (`slabflux::hft`)
- `enum class itch_msg_type : char { UNKNOWN = 0, ADD_ORDER = 'A', ORDER_EXECUTED = 'E', ORDER_CANCEL = 'X', ORDER_DELETE = 'D' }`
- `struct itch_event { itch_msg_type type; side_t side; uint64_t order_ref; uint32_t shares; uint32_t price; char stock[8]; }`
- `struct ouch_enter_order { char token[14]; side_t side; uint32_t shares; char stock[8]; uint32_t price; uint32_t tif; }`
- `bool decode_itch(std::span<const uint8_t> msg, itch_event& out) noexcept`: Decodes `'A'` (36 B), `'E'` (31 B), `'X'` (23 B), and `'D'` (19 B) big-endian payloads via `core::endian`.
- `std::size_t encode_ouch_enter(const ouch_enter_order& ord, std::span<uint8_t> out) noexcept`: Writes a 49-byte OUCH 4.2 `'O'` message (returns `49` or `0` if `out.size() < 49`).
- `std::size_t encode_ouch_cancel(const char token[14], uint32_t new_shares, std::span<uint8_t> out) noexcept`: Writes a 19-byte OUCH 4.2 `'X'` message (returns `19` or `0` if `out.size() < 19`).

### `drop_copy_ledger.hpp` (`slabflux::hft`)
- `struct alignas(64) audit_record` (`sizeof == 64`): Holds `seq_num`, `timestamp_ns`, `order_id`, `price`, `qty`, `side`, `risk_code`, `flags`, `symbol[8]`, `integrity_hash`, `reserved`, `pad`.
- `uint32_t compute_audit_hash(const audit_record& rec) noexcept`: FNV-1a 32-bit hash over the first 48 bytes of `rec`.
- `template <std::size_t Capacity = 4096> class alignas(64) drop_copy_ledger`:
  - `Capacity` must be a power of 2 (`MASK = Capacity - 1`).
  - `uint64_t record(uint64_t timestamp_ns, uint64_t order_id, const char symbol[8], side_t side, int64_t price, uint32_t qty, risk_reject_reason risk_code, uint16_t flags = 0) noexcept`
  - `const audit_record* get(uint64_t seq) const noexcept`: Returns `nullptr` if `seq == 0`, `seq >= next_seq_`, or overwritten (`next_seq_ - seq > Capacity`).
  - `bool verify_record(uint64_t seq) const noexcept`: Verifies slot `seq_num` and FNV-1a `integrity_hash`.
  - `uint64_t count() const noexcept`: Returns `next_seq_ - 1`.

### `cognitive_synapse.hpp` (`slabflux::hft`, Legacy Only)
- Guarded by `#if defined(SLABFLUX_ENABLE_LEGACY)`; references removed `BaseEngineRunner` alongside `io_uring*` and `prebaked_response`.
- `struct alignas(64) cognitive_synapse`: Defines `TOKEN_ACTION_BUY = 8554`, `initialize_template()`, and `on_fast_path(std::string_view method, std::string_view payload)`.

## 3. Integration & Constraints

- **Zero Allocation**: All codecs and the drop-copy ring operate strictly on caller-owned buffers or fixed-size inline arrays; no heap allocations occur on the hot path.
- **Bounds & Endianness**: `decode_fix`, `decode_itch`, `encode_ouch_enter`, and `encode_ouch_cancel` enforce explicit length checks before reading/writing. `itch_ouch_codec.hpp` relies on `slabflux::core::endian` for big-endian conversion.
- **Cache Alignment**: `audit_record` and `drop_copy_ledger` are `alignas(64)` with `static_assert(sizeof(audit_record) == 64)`.
- **Thread Safety**: `drop_copy_ledger` uses non-atomic `next_seq_` and is single-writer.
- **Headers**:
  - [`fix_codec.hpp`](../../../include/slabflux/hft/fix_codec.hpp)
  - [`itch_ouch_codec.hpp`](../../../include/slabflux/hft/itch_ouch_codec.hpp)
  - [`drop_copy_ledger.hpp`](../../../include/slabflux/hft/drop_copy_ledger.hpp)
  - [`cognitive_synapse.hpp`](../../../include/slabflux/hft/cognitive_synapse.hpp)
- **Sibling Docs**: [foundation_transport.md](foundation_transport.md), [fix_codec.md](fix_codec.md), [itch_ouch_codec.md](itch_ouch_codec.md), [drop_copy_ledger.md](drop_copy_ledger.md)
