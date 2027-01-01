# Blueprint: HFT Engine & Protocol Codecs

**Headers:** [`cognitive_synapse.hpp`](../../../include/slabflux/hft/cognitive_synapse.hpp), [`drop_copy_ledger.hpp`](../../../include/slabflux/hft/drop_copy_ledger.hpp), [`fix_codec.hpp`](../../../include/slabflux/hft/fix_codec.hpp), [`itch_ouch_codec.hpp`](../../../include/slabflux/hft/itch_ouch_codec.hpp)

## 1. Architectural Role
The `slabflux::hft` codecs and audit ring provide zero-allocation market-data decoding (ITCH 5.0), order-entry encoding (OUCH 4.2, FIX 4.4), and cache-line-aligned regulatory drop-copy logging.

## 2. Core Components & API Quick-Reference

### `drop_copy_ledger.hpp` (`slabflux::hft`)
- `struct alignas(64) audit_record` (`sizeof == 64`): stores `seq_num`, `timestamp_ns`, `order_id`, `price`, `qty`, `side_t side`, `risk_reject_reason risk_code`, `flags`, `char symbol[8]`, `integrity_hash`, `reserved`, `pad`.
- `uint32_t compute_audit_hash(const audit_record& rec) noexcept` — FNV-1a 32-bit hash over the first 48 bytes.
- `template <std::size_t Capacity = 4096> class alignas(64) drop_copy_ledger` (power-of-2 `Capacity`):
  - `uint64_t record(uint64_t timestamp_ns, uint64_t order_id, const char symbol[8], side_t side, int64_t price, uint32_t qty, risk_reject_reason risk_code, uint16_t flags = 0) noexcept` — writes slot, computes `integrity_hash`, returns monotonic `seq`.
  - `const audit_record* get(uint64_t seq) const noexcept` — returns `nullptr` if `seq == 0`, `seq >= next_seq_`, or overwritten (`next_seq_ - seq > Capacity`).
  - `bool verify_record(uint64_t seq) const noexcept` — validates `seq_num` and FNV-1a hash.
  - `uint64_t count() const noexcept` — returns `next_seq_ - 1`.

### `fix_codec.hpp` (`slabflux::hft`)
- `static constexpr char FIX_SOH = '\x01';`
- `struct fix_field { uint32_t tag{0}; std::string_view value{}; };`
- `struct fix_view` — `msg_type` (35), `cl_ord_id` (11), `symbol` (55), `side` (54), `order_qty` (38), `price_ticks` (44, decimal dot stripped), `checksum_ok`.
- `uint8_t fix_checksum(std::span<const uint8_t> bytes) noexcept` — modulo-256 byte sum.
- `bool decode_fix(std::string_view msg, fix_view& out) noexcept` — zero-copy parser requiring `msg.size() >= 16`, SOH framing, non-empty tag 35, and exact 3-digit tag 10 checksum.
- `std::size_t encode_fix_new_order_single(std::string_view sender, std::string_view target, uint32_t seq_num, std::string_view cl_ord_id, std::string_view symbol, char side, uint32_t qty, uint32_t price_cents, std::span<uint8_t> out) noexcept` — encodes `8=FIX.4.4`, `9=<BodyLength>`, `35=D`, and `10=<CheckSum>`.

### `itch_ouch_codec.hpp` (`slabflux::hft`)
- `enum class itch_msg_type : char { UNKNOWN = 0, ADD_ORDER = 'A', ORDER_EXECUTED = 'E', ORDER_CANCEL = 'X', ORDER_DELETE = 'D' };`
- `struct itch_event` (`type`, `side`, `order_ref`, `shares`, `price`, `char stock[8]`) and `struct ouch_enter_order` (`char token[14]`, `side`, `shares`, `char stock[8]`, `price`, `tif`).
- `bool decode_itch(std::span<const uint8_t> msg, itch_event& out) noexcept` — bounds-checked big-endian decoder for `'A'` (36 B), `'E'` (31 B), `'X'` (23 B), and `'D'` (19 B).
- `std::size_t encode_ouch_enter(const ouch_enter_order& ord, std::span<uint8_t> out) noexcept` — writes 49-byte OUCH 4.2 `'O'` frame (returns `0` if `out.size() < 49`).
- `std::size_t encode_ouch_cancel(const char token[14], uint32_t new_shares, std::span<uint8_t> out) noexcept` — writes 19-byte OUCH 4.2 `'X'` frame (returns `0` if `out.size() < 19`).

### `cognitive_synapse.hpp` (`slabflux::hft`, Deprecated)
- Guarded by `#if defined(SLABFLUX_ENABLE_LEGACY)`; references removed `BaseEngineRunner`.
- `struct alignas(64) cognitive_synapse`: `TOKEN_ACTION_BUY = 8554`, `initialize_template()`, `on_fast_path(std::string_view method, std::string_view payload)`.

## 3. Integration & Constraints
- **Zero Allocation**: `drop_copy_ledger`, `fix_codec`, and `itch_ouch_codec` use caller-owned buffers/spans and fixed arrays.
- **Byte Order**: `itch_ouch_codec` converts big-endian wire integers via `slabflux::core::endian::network_to_host*` / `host_to_network32`.
- **Legacy Gate**: `cognitive_synapse.hpp` is inactive unless `SLABFLUX_ENABLE_LEGACY` is defined.
- **Headers & Sibling Docs**:
  - [`drop_copy_ledger.hpp`](../../../include/slabflux/hft/drop_copy_ledger.hpp) ([`drop_copy_ledger.md`](./drop_copy_ledger.md))
  - [`fix_codec.hpp`](../../../include/slabflux/hft/fix_codec.hpp) ([`fix_codec.md`](./fix_codec.md))
  - [`itch_ouch_codec.hpp`](../../../include/slabflux/hft/itch_ouch_codec.hpp) ([`itch_ouch_codec.md`](./itch_ouch_codec.md))
  - [`cognitive_synapse.hpp`](../../../include/slabflux/hft/cognitive_synapse.hpp)
  - [`foundation_hft.md`](./foundation_hft.md), [`limit_order_book.md`](./limit_order_book.md), [`hft.index.md`](./hft.index.md)
