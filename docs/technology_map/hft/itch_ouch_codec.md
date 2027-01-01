# SlabFlux HFT: ITCH 5.0 & OUCH 4.2 Codec ([`slabflux/hft/itch_ouch_codec.hpp`](../../../include/slabflux/hft/itch_ouch_codec.hpp))

## Background & Purpose
- **Why It Exists:** Decoding binary exchange feeds and encoding order messages via heap-allocated message objects, unaligned pointer casts (which risk undefined behavior or hardware traps), or per-field serialization buffers introduces latency jitter and safety hazards on market-data and order-entry hot paths.
- **What It Is For & Where It Fits:** `itch_ouch_codec.hpp` provides zero-copy, bounds-checked NASDAQ ITCH 5.0 decoding (`decode_itch`) and zero-allocation NASDAQ OUCH 4.2 encoding (`encode_ouch_enter`, `encode_ouch_cancel`) in `slabflux::hft`, using `std::memcpy` and `slabflux::core::endian` helpers for safe big-endian conversion. Upstream market-data framing (such as `mold_soup_codec.hpp`) feeds raw spans into `decode_itch` to produce `itch_event` structs for `limit_order_book`, while outbound execution logic serializes `ouch_enter_order` or cancel requests into caller-owned `std::span<uint8_t>` buffers. Use it for NASDAQ ITCH 5.0 market-data parsing and OUCH 4.2 order submission.

## 1. Architectural Overview
Namespace: `slabflux::hft`

`itch_ouch_codec.hpp` provides zero-copy, bounds-checked decoding for NASDAQ ITCH 5.0 market data messages and zero-allocation encoding for NASDAQ OUCH 4.2 order entry messages. All multi-byte integer fields use big-endian wire order converted via `core::endian`.

## 2. Data Structures & Wire Layouts

### `enum class itch_msg_type : char`
| Enumerator | Value | Description |
| :--- | :--- | :--- |
| `UNKNOWN` | `0` | Uninitialized / unknown message |
| `ADD_ORDER` | `'A'` | Add Order (no MPID attribution), 36 bytes |
| `ORDER_EXECUTED` | `'E'` | Order Executed, 31 bytes |
| `ORDER_CANCEL` | `'X'` | Order Cancel, 23 bytes |
| `ORDER_DELETE` | `'D'` | Order Delete, 19 bytes |

### `struct itch_event`
| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `type` | `itch_msg_type` | `itch_msg_type::UNKNOWN` | Decoded message type |
| `side` | `side_t` | `side_t::BUY` | Buy/Sell indicator (populated for `'A'`) |
| `order_ref` | `uint64_t` | `0` | 64-bit order reference number |
| `shares` | `uint32_t` | `0` | Share quantity (populated for `'A'`, `'E'`, `'X'`) |
| `price` | `uint32_t` | `0` | 32-bit price (populated for `'A'`) |
| `stock` | `char[8]` | `{}` | 8-byte stock symbol (populated for `'A'`) |

### `struct ouch_enter_order`
| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `token` | `char[14]` | `{}` | 14-byte order token |
| `side` | `side_t` | `side_t::BUY` | `side_t::BUY` (`'B'`) or `side_t::SELL` (`'S'`) |
| `shares` | `uint32_t` | `0` | Order quantity |
| `stock` | `char[8]` | `{}` | 8-byte stock symbol |
| `price` | `uint32_t` | `0` | Order price |
| `tif` | `uint32_t` | `0` | Time-in-force |

## 3. Algorithms & Invariants
- **Endianness & Unaligned Safety (`detail`)**: `read_be32`, `read_be64`, and `write_be32` use `std::memcpy` into stack locals combined with `core::endian::network_to_host32`, `network_to_host64`, and `host_to_network32`, avoiding unaligned pointer dereferences.
- **ITCH 5.0 Decoding (`decode_itch`)**:
  - Resets `out = {}` and switches on `msg[0]`.
  - `'A'` (requires `msg.size() >= 36`): validates `msg[19]` is `'B'` or `'S'`, extracts `order_ref` at offset `11` (8B), `side` at `19` (1B), `shares` at `20` (4B), `stock` at `24` (8B), `price` at `32` (4B).
  - `'E'` (requires `msg.size() >= 31`): extracts `order_ref` at `11` (8B) and `shares` at `19` (4B).
  - `'X'` (requires `msg.size() >= 23`): extracts `order_ref` at `11` (8B) and `shares` at `19` (4B).
  - `'D'` (requires `msg.size() >= 19`): extracts `order_ref` at `11` (8B).
  - Returns `false` on empty span, truncated length, invalid side byte, or unsupported message type.
- **OUCH 4.2 Enter Order Encoding (`encode_ouch_enter`)**:
  - Requires `out.size() >= 49` (returns `0` otherwise).
  - Space-fills 49 bytes (`' '`), writes `'O'` at offset `0`, `token` (14B) at `1`, `'B'`/`'S'` at `15`, big-endian `shares` at `16`, `stock` (8B) at `20`, big-endian `price` at `28`, big-endian `tif` at `32`, and zero-fills bytes `36..48` (13 bytes for Firm/Display/Capacity/ISO/MinQty/CrossType/CustomerType). Returns `49`.
- **OUCH 4.2 Cancel Order Encoding (`encode_ouch_cancel`)**:
  - Requires `out.size() >= 19` (returns `0` otherwise).
  - Writes `'X'` at offset `0`, `token` (14B) at `1`, and big-endian `new_shares` at `15`. Returns `19`.

## 4. Public API & Signatures

```cpp
namespace slabflux::hft {

    enum class itch_msg_type : char { /* ... */ };
    struct itch_event { /* ... */ };
    struct ouch_enter_order { /* ... */ };

    [[nodiscard]] SLAB_FORCE_INLINE bool decode_itch(
        std::span<const uint8_t> msg, itch_event& out) noexcept;

    [[nodiscard]] SLAB_FORCE_INLINE std::size_t encode_ouch_enter(
        const ouch_enter_order& ord, std::span<uint8_t> out) noexcept;

    [[nodiscard]] SLAB_FORCE_INLINE std::size_t encode_ouch_cancel(
        const char token[14], uint32_t new_shares, std::span<uint8_t> out) noexcept;

}
```

## 5. Internal Dependencies
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp) — `network_to_host32`, `network_to_host64`, `host_to_network32`
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — `SLAB_FORCE_INLINE`, `SL_EXPECT_FALSE`
- [`slabflux/hft/limit_order_book.hpp`](../../../include/slabflux/hft/limit_order_book.hpp) — `side_t`
