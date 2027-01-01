# SlabFlux Net: Snapshot Sync ([`slabflux/net/snapshot_sync.hpp`](../../../include/slabflux/net/snapshot_sync.hpp))

## 1. Architectural Overview
When a node suffers Critical Desync beyond what incremental LSN retransmission can repair, replaying individual frames or performing blocking `recv()`/`wait()` syscalls stalls the `SQPOLL` event loop and risks committing partially received or corrupted state. `snapshot_sync` (in `slabflux::net`) addresses this as a legacy (`@deprecated`, guarded by `#if defined(SLABFLUX_ENABLE_LEGACY)`) bulk state-transfer mechanism that bypasses the incremental LSN pipe to perform an asynchronous, bit-perfect bulk memory clone over a peer socket via `io_uring`.

It chains header and body `MSG_WAITALL` receives via `io_uring` (`IOSQE_IO_LINK`) directly into `local_slab_`, verifies the payload against `snapshot_header::state_hash` using `integrity_validator`, and atomically advances `sf_node_ctx::current_lsn` and `committed_lsn` with release semantics upon CQE reaping. Use only when maintaining legacy `SLABFLUX_ENABLE_LEGACY` desync recovery paths.

## 2. Data Structures, Memory Layout & Alignment
### `template<typename SlabType> class snapshot_sync`
- **Nested `struct alignas(16) snapshot_header`:**
  - `uint64_t lsn` — Logical Sequence Number of the transferred snapshot.
  - `uint64_t state_hash` — Expected integrity checksum of the slab payload.
- **Members:**
  - `SlabType& local_slab_` — Reference to the destination slab memory overwritten by the bulk transfer.
  - `slabflux::core::sf_node_ctx& context_` — Node context whose LSN watermarks are updated upon validation.
  - `snapshot_header remote_header_{0, 0}` — 16-byte aligned staging header populated by the first linked SQE.

## 3. Algorithms, Concurrency & Invariants
- **Linked Kernel Reception (`ingest_snapshot_async`):**
  1. Acquires `sqe1` and prepares `io_uring_prep_recv(sqe1, peer_fd, &remote_header_, sizeof(remote_header_), MSG_WAITALL)` with `IOSQE_IO_LINK` and `user_data = 0`.
  2. Acquires `sqe2` and prepares `io_uring_prep_recv(sqe2, peer_fd, &local_slab_, sizeof(local_slab_), MSG_WAITALL)` with `user_data = 0x5452414E` (`"TRAN"`).
  3. Submits both linked SQEs via `io_uring_submit(&ring)`, guaranteeing the kernel executes the body read only after the header read completes.
- **Integrity Verification & Commit (`finalize_transfer`):**
  - Invoked by the CQE poller when `user_data == 0x5452414E`.
  - Computes `integrity_validator::compute_checksum(&local_slab_, sizeof(local_slab_))`.
  - If `computed_hash != remote_header_.state_hash` (`SL_EXPECT_FALSE`), invokes `slabflux::core::handle_critical_error(...)`.
  - Atomically publishes `remote_header_.lsn` to `context_.current_lsn` and `context_.committed_lsn` using `std::memory_order_release`.

## 4. Public API & Signatures
- `snapshot_sync(SlabType& slab, slabflux::core::sf_node_ctx& ctx)` — Binds the target slab and node context.
- `void ingest_snapshot_async(int peer_fd, struct io_uring& ring) noexcept` — Chains header and body `MSG_WAITALL` receives onto `ring` and submits them.
- `void finalize_transfer() noexcept` — Validates the received slab checksum and advances `current_lsn` and `committed_lsn`.

## 5. Internal Dependencies
- `entity_slab.hpp` (legacy removed header; required when `SLABFLUX_ENABLE_LEGACY` is defined)
- `sf_node_ctx.hpp` (legacy context header; required when `SLABFLUX_ENABLE_LEGACY` is defined)
- [`slabflux/core/integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp)
