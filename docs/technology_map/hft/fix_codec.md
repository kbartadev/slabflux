# SlabFlux HFT: FIX Codec ([`slabflux/hft/fix_codec.hpp`](../../../include/slabflux/hft/fix_codec.hpp))

## 1. Architectural Overview
Namespace: `slabflux::hft`

General-purpose FIX parsers that allocate `std::string`s, `std::map`s of tag-value pairs, or intermediate formatting buffers incur heap allocation jitter, pointer chasing, and redundant data copies on every inbound or outbound order message. `fix_codec.hpp` eliminates these overheads on HFT order-entry and execution-report paths with a zero-allocation, bounds-checked FIX 4.2/4.4 `tag=value` codec delimited by SOH (`0x01`). Inbound network handlers call `decode_fix()` to populate a non-owning `fix_view` (`std::string_view` slices plus parsed `order_qty` and `price_ticks`) with strict tag-10 modulo-256 checksum verification via `fix_checksum`, while outbound order-routing paths call `encode_fix_new_order_single()` to serialize `35=D` (`NewOrderSingle`) messages directly into a caller-owned `std::span<uint8_t>`, computing `BodyLength(9)` and `CheckSum(10)` without heap allocations or payload copies.

## 2. Data Structures & Constants

- `static constexpr char FIX_SOH = '\x01'`: Standard FIX field delimiter.

### `struct fix_field`
| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `tag` | `uint32_t` | `0` | Numeric FIX tag |
| `value` | `std::string_view` | `{}` | Non-owning view into the field value |

### `struct fix_view`
Decoded view populated by `decode_fix`:

| Field | Type | Default | FIX Tag | Description |
| :--- | :--- | :--- | :--- | :--- |
| `msg_type` | `std::string_view` | `{}` | `35` | Message type (e.g., `"D"`, `"F"`, `"8"`) |
| `cl_ord_id` | `std::string_view` | `{}` | `11` | Client order ID |
| `symbol` | `std::string_view` | `{}` | `55` | Instrument symbol |
| `side` | `char` | `0` | `54` | First character of side value (or `0` if empty) |
| `order_qty` | `uint32_t` | `0` | `38` | Parsed unsigned 32-bit order quantity |
| `price_ticks` | `int64_t` | `0` | `44` | Raw integer digits parsed from tag `44` (ignoring `'.'`) |
| `checksum_ok` | `uint32_t` | `0` | `10` | Set to `1` when tag `10` checksum verification succeeds |

## 3. Algorithms & Invariants
- **Checksum (`fix_checksum`)**: Sums all bytes in the input `std::span<const uint8_t>` into a `uint32_t` accumulator and returns `static_cast<uint8_t>(sum & 0xFFu)` (standard FIX modulo-256 checksum).
- **Zero-Copy Decoding (`decode_fix`)**:
  - Rejects messages shorter than 16 bytes (`SL_EXPECT_FALSE(msg.size() < 16)`).
  - Scans `tag=value\x01` pairs sequentially; any missing `'='`, missing `FIX_SOH`, or non-numeric/overflowing `tag` fails immediately.
  - Extracts tags `35`, `11`, `55`, `54`, `38` (validated via `fix_detail::parse_u32`), `44` (validated via `fix_detail::parse_i64_digits`, which skips `'.'` and requires at least one ASCII digit), and `10`.
  - Stops scanning upon encountering tag `10` (`CheckSum`), which must have a 3-character numeric value.
  - Requires `saw_csum == true`, valid `trailer_pos`, non-empty `out.msg_type`, and exact match between `wire_csum` and `fix_checksum` over `[0, trailer_pos)`. Sets `out.checksum_ok = 1` on success.
- **Encoding (`encode_fix_new_order_single`)**:
  - Stages the message body (`35=D`, `49=`, `56=`, `34=`, `11=`, `55=`, `54=`, `38=`, `44=`) into a fixed 256-byte stack buffer `body[256]`.
  - Writes `8=FIX.4.4\x019=<blen>\x01` followed by `body` into `out`, computes `fix_checksum` over the written prefix, and appends `10=%03u\x01`.
  - Returns total bytes written, or `0` if either the internal 256-byte body buffer or caller `out` span is exceeded.

## 4. Public API & Signatures

```cpp
namespace slabflux::hft {

    static constexpr char FIX_SOH = '\x01';

    struct fix_field {
        uint32_t         tag{0};
        std::string_view value{};
    };

    struct fix_view {
        std::string_view msg_type{};
        std::string_view cl_ord_id{};
        std::string_view symbol{};
        char             side{0};
        uint32_t         order_qty{0};
        int64_t          price_ticks{0};
        uint32_t         checksum_ok{0};
    };

    [[nodiscard]] SLAB_FORCE_INLINE uint8_t fix_checksum(std::span<const uint8_t> bytes) noexcept;

    [[nodiscard]] inline bool decode_fix(std::string_view msg, fix_view& out) noexcept;

    [[nodiscard]] inline std::size_t encode_fix_new_order_single(
        std::string_view sender, std::string_view target, uint32_t seq_num,
        std::string_view cl_ord_id, std::string_view symbol,
        char side, uint32_t qty, uint32_t price_cents,
        std::span<uint8_t> out) noexcept;

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — `SLAB_FORCE_INLINE`, `SL_EXPECT_FALSE`
