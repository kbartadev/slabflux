# SLABFLUX HFT Technology Map: Index

## Overview
High-frequency trading workloads demand nanosecond-scale wire-to-order determinism, zero heap allocation on the hot path, strict pre-trade risk enforcement, and immutable post-trade regulatory auditability. Sitting atop SlabFlux's `io_uring` transport, `core` memory pools, and `core::endian` primitives, the `slabflux::hft` domain decodes exchange feeds (ITCH 5.0, MoldUDP64, SoupBinTCP, FIX), gates orders through `pre_trade_risk` and `limit_order_book`, logs decisions to `drop_copy_ledger`, and dispatches responses via `matrix_nexus`, `stall_free_nexus`, and `zero_copy_egress`.

## 1. High-Frequency Trading Domain
- [Blueprint: HFT Engine](./blueprint_hft.md) — Quick-reference for `drop_copy_ledger`, `fix_codec`, `itch_ouch_codec`, and the deprecated `cognitive_synapse` bridge.
- [Foundation: HFT Engine](./foundation_hft.md) — Architectural rationale for zero-allocation wire codecs and immutable cache-line-aligned post-trade auditability.

## 2. Components & Additional References
- [HFT Transport Index](./transport.index.md) — Sub-index for HFT wire serialization and exchange protocol codecs.
- [HFT Docs](./hft.md) — Domain overview summarizing `slabflux::hft` data structures, codecs, order book, risk gate, and execution nexus components.
- [Matrix Nexus Docs](./matrix_nexus.md) — `io_uring` `SQPOLL` + multishot-receive ingress engine feeding zero-copy chunks into `tcp_stream_defragmenter` and `baremetal_parser`.
- [Transport Blueprint](./blueprint_transport.md) | [Foundation](./foundation_transport.md) — Blueprint and rationale for zero-copy `std::span` / `std::string_view` exchange protocol framing and audit logging.

## Source-Aligned Header Docs
- [Zero Copy Egress Docs](./zero_copy_egress.md) — Low-latency TCP egress path using 64-byte aligned `prebaked_response` templates, branchless 4-digit ASCII patching, `_mm_clwb`, and `io_uring_prep_send_zc`.

## Additional Components
- [Drop Copy Ledger Docs](./drop_copy_ledger.md) — Fixed-capacity circular regulatory audit ring storing 64-byte `audit_record` entries with FNV-1a 32-bit integrity hashes.
- [FIX Codec Docs](./fix_codec.md) — Zero-copy FIX 4.2/4.4 SOH-delimited parser with tag-10 checksum verification and FIX 4.4 `NewOrderSingle` (`35=D`) encoder.
- [ITCH OUCH Codec Docs](./itch_ouch_codec.md) — Bounds-checked big-endian decoder for NASDAQ ITCH 5.0 market data and encoder for OUCH 4.2 order-entry/cancel frames.
- [Limit Order Book Docs](./limit_order_book.md) — Fixed-capacity, zero-allocation L2/L3 order book combining an open-addressing order-ID hash table with flat price-level arrays for O(1) BBO access.
- [Mold Soup Codec Docs](./mold_soup_codec.md) — Zero-copy big-endian framing codecs for NASDAQ MoldUDP64 multicast and SoupBinTCP point-to-point session transport.
- [Pre Trade Risk Docs](./pre_trade_risk.md) — Deterministic pre-trade risk gate enforcing an atomic kill switch, price/quantity sanity, fat-finger collars, 128-bit notional caps, and net position limits.
- [Stall Free Nexus Docs](./stall_free_nexus.md) — `io_uring` `SQPOLL` multishot-receive engine with adaptive `_mm_pause()` backoff and AVX2-framed CQE batch dispatch.
