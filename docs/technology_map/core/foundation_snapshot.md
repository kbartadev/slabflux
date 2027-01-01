# Foundation: State Capture & Replay

## 1. Theoretical & Hardware Foundation

Low-latency stateful engines must persist checkpoints and recover state without stalling the compute core on kernel page-cache writeback, disk seek latency, or cache-line eviction:

- **Non-Temporal Streaming Snapshots:** Standard store instructions allocate modified cache lines in L1/L2, evicting hot-path state during large memory dumps. Streaming stores (`_mm512_stream_si512` / `_mm256_stream_si256`) write through write-combining buffers directly to memory-mapped pages (`MAP_SHARED | MAP_POPULATE`), followed by `_mm_sfence()` and `msync(..., MS_ASYNC)` so the compute core does not block on storage flush.
- **Asynchronous `io_uring` + `O_DIRECT` Checkpointing:** Bypassing the OS page cache with `O_DIRECT` requires page-aligned buffers (`alignof >= 4096`) and sector-multiple sizes (`sizeof % 512 == 0`). Pairing `io_uring` with `IORING_SETUP_SQPOLL`, pre-registered hugepage buffers (`MAP_HUGETLB | MAP_HUGE_2MB`, `MAP_LOCKED`), and vectored writes (`io_uring_prep_writev`) offloads NVMe submission and completion polling from the compute thread.
- **Zero-Copy `mmap` Journal Replay:** Reconstructing state from an append-only log maps the journal read-only with `MAP_SHARED | MAP_POPULATE`, pre-faulting page tables and streaming fixed `wire_frame_lsn` records directly into the execution engine up to a target Log Sequence Number (`lsn`).

## 2. Grounding in Codebase

- [`include/slabflux/core/snapshot_engine.hpp`](../../../include/slabflux/core/snapshot_engine.hpp)
  - `slabflux::core::snapshot_manager<Engine>::freeze(const Engine& engine, const char* path)`: Maps the target file with `MAP_SHARED | MAP_POPULATE`, streams `engine` via `_mm512_stream_si512` (`__AVX512F__`), `_mm256_stream_si256` (`__AVX2__`), or scalar fallback, flushes with `_mm_sfence()`, and schedules writeback via `msync(map, sizeof(Engine), MS_ASYNC)`.
- [`include/slabflux/core/snapshot_manager.hpp`](../../../include/slabflux/core/snapshot_manager.hpp)
  - `slabflux::compute::snapshot_manager<StateLogic>`: Enforces `alignof(StateLogic) >= 4096` and `sizeof(StateLogic) % 512 == 0`; opens with `O_DIRECT | O_SYNC`; initializes `io_uring` with `IORING_SETUP_SQPOLL` and `io_uring_register_buffers`; allocates 2MB hugepage-backed shadow memory (`MAP_HUGETLB | MAP_HUGE_2MB`, `MAP_LOCKED`, `MAP_POPULATE` with fallbacks); provides `async_snapshot(const StateLogic& live_state, uint64_t lsn)` via `io_uring_prep_writev` (4096-byte aligned `header_lsn_` + `live_state`) and `restore(StateLogic& target_state)` via `pread`.
- [`include/slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp)
  - `slabflux::core::replay_saga<Payload>::execute(const char* path, uint64_t target_lsn = 0)`: Maps the journal with `MAP_SHARED | MAP_POPULATE`, iterates `wire_frame_lsn<Payload>` entries, calls `engine_.propagate(static_cast<int32_t>(frame.payload), frame.lsn)` on `vector_lane_256<64>` and `context_.commit(frame.lsn)` on `sf_node_ctx`.

## 3. References

1. Axboe, Jens. "Efficient IO with io_uring", Oracle, 2019.
2. Kleppmann, Martin. *Designing Data-Intensive Applications*, O'Reilly Media, 2017.
3. Fowler, Martin. "Event Sourcing", martinfowler.com, 2005.
