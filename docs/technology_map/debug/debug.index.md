# SLABFLUX Debug & Audit Technology Map: Index

## Overview
- **Why it exists:** Deterministic low-latency systems cannot rely on interactive debuggers or blocking log I/O on the hot path; instead, failures and state divergence must be diagnosed offline by replaying LSN-ordered journals and verifying bit-level state parity.
- **How it fits in SlabFlux:** Positioned in the **Durability, Replication & Verification** layer (`slabflux::debug`), it documents legacy post-mortem replay validation prototypes alongside modern `compute::replay_validator` and `bridge` audit primitives.

## 1. Zero-Latency Tracing
- [Blueprint: Audit Logging](./blueprint_audit.md) — Quick-reference for the legacy `slabflux::debug::replay_validator` post-mortem journal replay prototype.
- [Foundation: Audit Logging](./foundation_audit.md) — Architectural context and deprecation status of the `#if defined(SLABFLUX_ENABLE_LEGACY)` `replay_validator.hpp` prototype.

## Additional Components
- [Replay Validator Docs](./replay_validator.md) — Detailed specification of the legacy `replay_validator` component for `[start_lsn, end_lsn]` bit-level state replay validation.
