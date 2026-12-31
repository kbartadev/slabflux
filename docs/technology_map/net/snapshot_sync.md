# SlabFlux Net: Snapshot Sync (`slabflux/net/snapshot_sync.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: Handles bit-perfect state transfers between nodes.

- Receive a full state snapshot from a peer.
- Called by CQE poll when user_data matches 0x5452414E.

## 2. Declared Symbols
- `class snapshot_sync`
- `struct snapshot_header`
- `struct io_uring`
- `struct io_uring_sqe`

## 3. Internal Dependencies
- `slabflux/core/integrity_validator.hpp`
