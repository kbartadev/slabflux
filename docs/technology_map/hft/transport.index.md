# SLABFLUX Transport Technology Map: Index

## Overview
- **Why It Exists:** Financial exchange protocols split between ASCII `tag=value` framing (FIX) and fixed-offset big-endian binary framing (ITCH/OUCH), both requiring bounds-checked, zero-allocation serialization to minimize wire-to-domain latency.
- **How It Fits into SlabFlux:** This sub-index organizes the HFT-specific wire serialization and audit-boundary documentation inside `slabflux::hft`, complementing the general HTTP/JSON wire parsers in the `transport` subsystem.

## 1. Wire Serialization & Transport
- [Blueprint: Transport](./blueprint_transport.md) — API quick-reference for `itch_ouch_codec.hpp`, `fix_codec.hpp`, `drop_copy_ledger.hpp`, and legacy `cognitive_synapse.hpp`.
- [Foundation: Transport](./foundation_transport.md) — Hardware and memory-safety rationale for zero-copy `std::span` / `std::string_view` framing and explicit bounds validation.

For wire-level HTTP/JSON parsers and producers, see the [Transport Subsystem Index](../transport/transport.index.md).
