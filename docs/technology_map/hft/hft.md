# SlabFlux HFT: High-Frequency Trading Domain

**Directory:** [`include/slabflux/hft/`](../../../include/slabflux/hft)  
**Namespace:** `slabflux::hft`

## 1. Architectural Overview
Standard C++ networking, containers, and serialization libraries rely on kernel-space socket reads, dynamic heap allocations, virtual dispatch, and unaligned structures, introducing tail-latency spikes, allocator contention, and cache misses unacceptable in high-frequency trading. Sitting between `slabflux::core` / `slabflux::transport` primitives and exchange-facing market data or order-entry flows, `slabflux::hft` unifies kernel-bypassing ingress (`matrix_nexus`, `stall_free_nexus`), zero-copy wire codecs (`fix_codec`, `itch_ouch_codec`, `mold_soup_codec`), deterministic order-book and risk engines (`limit_order_book`, `pre_trade_risk`), cache-line-aligned regulatory audit logging (`drop_copy_ledger`), and zero-copy egress (`zero_copy_egress`). All hot-path components operate on caller-owned buffers, fixed-capacity arrays, and `std::span` / `std::string_view` slices to eliminate heap allocation and allocator jitter, making this module the entry point for market-data ingestion, order book state, risk checks, audit trails, and order egress.

## 2. Data Structures & Memory Layout
- **Audit Logging ([`drop_copy_ledger.hpp`](../../../include/slabflux/hft/drop_copy_ledger.hpp))**:
  - `struct alignas(64) audit_record` (`sizeof == 64`): Fixed single-cache-line audit entry containing `seq_num`, `timestamp_ns`, `order_id`, `price`, `qty`, `side_t side`, `risk_reject_reason risk_code`, `flags`, `char symbol[8]`, `integrity_hash`, `reserved`, and padding.
  - `template <std::size_t Capacity = 4096> class alignas(64) drop_copy_ledger`: Power-of-two ring buffer storing `audit_record` entries.
- **Protocol Codecs**:
  - [`fix_codec.hpp`](../../../include/slabflux/hft/fix_codec.hpp): `FIX_SOH` (`'\x01'`), `fix_field`, and `fix_view` (zero-copy parsed view of FIX 4.4 tags `35`, `11`, `55`, `54`, `38`, `44`, and tag `10` checksum status).
  - [`itch_ouch_codec.hpp`](../../../include/slabflux/hft/itch_ouch_codec.hpp): `itch_msg_type` (`ADD_ORDER = 'A'`, `ORDER_EXECUTED = 'E'`, `ORDER_CANCEL = 'X'`, `ORDER_DELETE = 'D'`), `itch_event`, and `ouch_enter_order`.
  - [`mold_soup_codec.hpp`](../../../include/slabflux/hft/mold_soup_codec.hpp): `moldudp64_header` and `soup_packet` for MoldUDP64 and SoupBinTCP framing.
- **Order Book & Risk**:
  - [`limit_order_book.hpp`](../../../include/slabflux/hft/limit_order_book.hpp): `side_t`, `top_of_book`, and `template <std::size_t MaxOrders = 4096, std::size_t MaxLevels = 1024> class alignas(64) limit_order_book`.
  - [`pre_trade_risk.hpp`](../../../include/slabflux/hft/pre_trade_risk.hpp): `risk_reject_reason`, `risk_limits`, and `class alignas(64) pre_trade_risk`.
- **Execution & Egress Nexus**:
  - [`matrix_nexus.hpp`](../../../include/slabflux/hft/matrix_nexus.hpp): `inbound_frame`.
  - [`stall_free_nexus.hpp`](../../../include/slabflux/hft/stall_free_nexus.hpp): `template<typename BusinessLogic, size_t PoolCapacity = 1024> struct alignas(64) stall_free_nexus`.
  - [`zero_copy_egress.hpp`](../../../include/slabflux/hft/zero_copy_egress.hpp): `IoBufferConvertible`-constrained zero-copy egress helpers.
  - [`cognitive_synapse.hpp`](../../../include/slabflux/hft/cognitive_synapse.hpp): Deprecated legacy prototype (`struct alignas(64) cognitive_synapse`), guarded by `#if defined(SLABFLUX_ENABLE_LEGACY)`.

## 3. Algorithms & Invariants
- **Zero-Allocation Parsing & Encoding**: `decode_fix` and `decode_itch` validate frame lengths and delimiters in place over `std::string_view` / `std::span<const uint8_t>` without copying payloads; `encode_fix_new_order_single`, `encode_ouch_enter`, and `encode_ouch_cancel` write directly into caller-provided `std::span<uint8_t>` buffers.
- **Network Byte Order**: `itch_ouch_codec.hpp` and `mold_soup_codec.hpp` decode/encode big-endian wire integers via `slabflux::core::endian`.
- **Audit Integrity**: `compute_audit_hash` computes a 32-bit FNV-1a hash over the first 48 bytes of each `audit_record`, verified on read by `drop_copy_ledger::verify_record`.

## 4. Public API & Usage
- **FIX 4.4**: `fix_checksum`, `decode_fix`, `encode_fix_new_order_single`.
- **ITCH 5.0 / OUCH 4.2**: `decode_itch`, `encode_ouch_enter`, `encode_ouch_cancel`.
- **Drop-Copy Audit**: `compute_audit_hash`, `drop_copy_ledger::record`, `drop_copy_ledger::get`, `drop_copy_ledger::verify_record`, `drop_copy_ledger::count`.

## 5. Headers & Related Docs
- Index & Foundations: [`hft.index.md`](./hft.index.md), [`blueprint_hft.md`](./blueprint_hft.md), [`foundation_hft.md`](./foundation_hft.md)
- Component Docs: [`drop_copy_ledger.md`](./drop_copy_ledger.md), [`fix_codec.md`](./fix_codec.md), [`itch_ouch_codec.md`](./itch_ouch_codec.md), [`limit_order_book.md`](./limit_order_book.md), [`mold_soup_codec.md`](./mold_soup_codec.md), [`pre_trade_risk.md`](./pre_trade_risk.md), [`matrix_nexus.md`](./matrix_nexus.md), [`stall_free_nexus.md`](./stall_free_nexus.md), [`zero_copy_egress.md`](./zero_copy_egress.md)

## Bibliography
1. FIX Protocol Ltd. "Financial Information eXchange (FIX) Protocol Specification".
2. CME Group. "CME MDP 3.0 Market Data Protocol Specification".
3. LMAX Exchange. "Disruptor: High performance alternative to bounded queues for exchanging data between concurrent threads", 2011.
