# Foundation: HFT Engine

## 1. Theoretical & Hardware Foundation
High-frequency trading (HFT) execution paths require deterministic, zero-allocation message handling and immutable post-trade auditability:

- **Zero-Allocation Wire Codecs**: Market data (ITCH 5.0) and order entry (OUCH 4.2, FIX 4.2/4.4) protocols are decoded directly from `std::span<const uint8_t>` / `std::string_view` slices into stack-local structs without heap allocation.
- **Cache-Line-Sized Audit Records**: Regulatory drop-copy ledgers store fixed 64-byte `alignas(64)` records in a power-of-two circular ring, keeping each audit entry within a single cache line and tagging the first 48 bytes with a deterministic FNV-1a integrity hash.
- **Legacy Reactor Prototype**: `cognitive_synapse` captures an earlier `io_uring`-backed ingress/egress reactor prototype (now deprecated and guarded behind `SLABFLUX_ENABLE_LEGACY`).

## 2. Grounding in Codebase
- [`include/slabflux/hft/drop_copy_ledger.hpp`](../../../include/slabflux/hft/drop_copy_ledger.hpp):
  - `audit_record` (`alignas(64)`, `static_assert(sizeof(audit_record) == 64)`), `compute_audit_hash(const audit_record&)` (FNV-1a over the first 48 bytes), and `drop_copy_ledger<Capacity = 4096>` (`record`, `get`, `verify_record`, `count`).
- [`include/slabflux/hft/fix_codec.hpp`](../../../include/slabflux/hft/fix_codec.hpp):
  - `FIX_SOH` (`'\x01'`), `fix_field`, `fix_view`, `fix_checksum`, `decode_fix`, and `encode_fix_new_order_single`.
- [`include/slabflux/hft/itch_ouch_codec.hpp`](../../../include/slabflux/hft/itch_ouch_codec.hpp):
  - `itch_msg_type` (`ADD_ORDER = 'A'`, `ORDER_EXECUTED = 'E'`, `ORDER_CANCEL = 'X'`, `ORDER_DELETE = 'D'`), `itch_event`, `ouch_enter_order`, `decode_itch`, `encode_ouch_enter`, and `encode_ouch_cancel`.
- [`include/slabflux/hft/cognitive_synapse.hpp`](../../../include/slabflux/hft/cognitive_synapse.hpp):
  - Deprecated legacy prototype guarded by `#if defined(SLABFLUX_ENABLE_LEGACY)` (references removed `BaseEngineRunner`); defines `cognitive_synapse` (`alignas(64)`).

## 3. References
1. **Harris, L.** (2003). *Trading and Exchanges: Market Microstructure for Practitioners*.
2. **LMAX Exchange**. (2011). *The LMAX Architecture*. (Mechanical sympathy and memory-bound order execution).
