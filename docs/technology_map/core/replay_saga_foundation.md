# Foundation: Replay Saga ([`slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp))

## 1. Theoretical & Hardware Foundation
Deterministic event-sourced systems reconstruct state after a crash or failover by replaying durable log frames in exact Logical Sequence Number (LSN) order. Performing per-frame `read()` system calls over 64-byte wire frames incurs kernel-transition overhead on every record.

`replay_saga` eliminates per-frame read syscalls by mapping the entire durable journal into the process address space:
- **Zero-Copy Pre-Faulted `mmap`**: `execute()` opens the journal with `O_RDONLY | O_CLOEXEC`, queries its size with `fstat`, and maps the file using `mmap(nullptr, st.st_size, PROT_READ, MAP_SHARED | MAP_POPULATE, fd, 0)`. `MAP_POPULATE` pre-faults page-table entries ahead of sequential iteration.
- **Deterministic State Propagation**: The mapped region is interpreted as an array of `wire_frame_lsn<Payload>` records. Each frame's payload and `lsn` are fed directly into `slabflux::compute::vector_lane_256<64>::propagate(...)`, and `sf_node_ctx::commit(frame.lsn)` advances the committed LSN horizon. Replay can run to completion (`target_lsn == 0`) or halt as soon as `frame.lsn >= target_lsn`.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::replay_saga<Payload>`: holds references to `slabflux::compute::vector_lane_256<64>& engine_` and `sf_node_ctx& context_`.
  - `execute(const char* path, uint64_t target_lsn = 0)`: maps the journal file with `MAP_SHARED | MAP_POPULATE`, iterates `total_frames = st.st_size / sizeof(wire_frame_lsn<Payload>)`, calls `engine_.propagate(static_cast<int32_t>(frame.payload), frame.lsn)` and `context_.commit(frame.lsn)`, and unmaps/closes on exit.

## 3. References
1. **Mohan, C., Haderle, D., Lindsay, B., Pirahesh, H., & Schwarz, P.** (1992). *ARIES: A Transaction Recovery Method Supporting Fine-Granularity Locking and Partial Rollbacks Using Write-Ahead Logging*. ACM Transactions on Database Systems, 17(1), 94-162.
2. **Gorman, M.** (2004). *Understanding the Linux Virtual Memory Manager*. Prentice Hall.
