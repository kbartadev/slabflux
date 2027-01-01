# SlabFlux HFT: MoldUDP64 & SoupBinTCP Codecs ([`slabflux/hft/mold_soup_codec.hpp`](../../../include/slabflux/hft/mold_soup_codec.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Naive exchange protocol parsers allocate `std::vector` or `std::string` buffers per packet, copy payloads out of NIC receive rings, or cast raw wire pointers to packed structs (causing undefined behavior from unaligned access and strict-aliasing violations). On high-rate market data feeds, per-packet heap allocations, copies, and unvalidated length fields introduce tail-latency jitter and out-of-bounds read risks.
- **What It Is For & Where It Fits:** Provides zero-copy framing codecs for NASDAQ MoldUDP64 multicast market data packets and SoupBinTCP point-to-point session frames. Upstream network/ring receivers pass raw `std::span<const uint8_t>` packet buffers into `decode_moldudp64_header`, `for_each_moldudp64_message`, or `decode_soupbintcp`, which yield non-owning `std::span<const uint8_t>` payload slices to downstream feed handlers (and `encode_soupbintcp` frames outbound session payloads) using `core::endian` helpers. Use this component whenever decoding or framing NASDAQ-style MoldUDP64 or SoupBinTCP wire traffic on the hot path.

## 1. Architectural Overview
Namespace: `slabflux::hft`

`mold_soup_codec.hpp` implements zero-copy framing codecs for NASDAQ MoldUDP64 (multicast market data transport) and SoupBinTCP (point-to-point TCP session transport). All multi-byte lengths and sequence numbers are big-endian, converted via `core::endian` using `std::memcpy`-safe helpers.

## 2. Data Structures & Wire Layouts

### MoldUDP64
`struct moldudp64_header` (decodes a 20-byte wire header):

| Field | Type | Wire Offset | Size | Description |
| :--- | :--- | :--- | :--- | :--- |
| `session` | `char[10]` | `0` | 10 B | Session identifier |
| `sequence_number` | `uint64_t` | `10` | 8 B | First message sequence number (big-endian) |
| `message_count` | `uint16_t` | `18` | 2 B | Number of messages (`0xFFFF` = end-of-session heartbeat) |

### SoupBinTCP
`struct soup_packet` (represents a decoded `[2B BE length][1B type][payload]` frame):

| Field | Type | Default | Description |
| :--- | :--- | :--- | :--- |
| `type` | `char` | `0` | 1-byte SoupBinTCP packet type |
| `payload` | `std::span<const uint8_t>` | `{}` | Non-owning view of packet payload (`plen - 1` bytes) |
| `consumed_bytes` | `std::size_t` | `0` | Total wire bytes consumed (`2 + plen`) |

## 3. Algorithms & Invariants
- **MoldUDP64 Header Decoding (`decode_moldudp64_header`)**: Requires `pkt.size() >= 20`. Copies the 10-byte session ID and decodes `sequence_number` (64-bit BE) and `message_count` (16-bit BE).
- **MoldUDP64 Message Iteration (`for_each_moldudp64_message`)**:
  - Decodes the 20-byte header; returns `0xFFFFu` if header decoding fails.
  - If `message_count == 0` or `message_count == 0xFFFFu` (heartbeat / end-of-session), returns `0` without invoking `cb`.
  - Iterates `message_count` times starting at offset `20`, reading each 2-byte big-endian message length `mlen`, bounds-checking `off + 2 <= pkt.size()` and `off + mlen <= pkt.size()`, and invoking `cb(std::span<const uint8_t>(pkt.data() + off, mlen), hdr.sequence_number + i)`.
  - Returns `hdr.message_count` on success, or `0xFFFFu` on truncated/corrupt framing.
- **SoupBinTCP Decoding (`decode_soupbintcp`)**:
  - Resets `out = {}`. Requires `stream.size() >= 3`.
  - Reads 2-byte big-endian `plen`; rejects `plen < 1` (since packet type consumes 1 byte) and `stream.size() < 2 + plen`.
  - Populates `out.type`, `out.payload`, and `out.consumed_bytes = 2 + plen`.
- **SoupBinTCP Encoding (`encode_soupbintcp`)**:
  - Rejects `payload.size() > 65534u` (since `1 + payload.size()` must fit in `uint16_t`) and `out.size() < 3 + payload.size()`, returning `0`.
  - Writes 2-byte big-endian `1 + payload.size()`, 1-byte `type`, and copies `payload`. Returns total bytes written (`3 + payload.size()`).

## 4. Public API & Signatures

```cpp
namespace slabflux::hft {

    struct moldudp64_header {
        char     session[10]{};
        uint64_t sequence_number{0};
        uint16_t message_count{0};
    };

    [[nodiscard]] SLAB_FORCE_INLINE bool decode_moldudp64_header(
        std::span<const uint8_t> pkt, moldudp64_header& out) noexcept;

    template <typename Callback>
    [[nodiscard]] inline uint16_t for_each_moldudp64_message(
        std::span<const uint8_t> pkt, Callback&& cb) noexcept;

    struct soup_packet {
        char                      type{0};
        std::span<const uint8_t>  payload{};
        std::size_t               consumed_bytes{0};
    };

    [[nodiscard]] SLAB_FORCE_INLINE bool decode_soupbintcp(
        std::span<const uint8_t> stream, soup_packet& out) noexcept;

    [[nodiscard]] SLAB_FORCE_INLINE std::size_t encode_soupbintcp(
        char type, std::span<const uint8_t> payload, std::span<uint8_t> out) noexcept;

}
```

## 5. Internal Dependencies
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp) — `network_to_host16`, `network_to_host64`, `host_to_network16`
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — `SLAB_FORCE_INLINE`, `SL_EXPECT_FALSE`
