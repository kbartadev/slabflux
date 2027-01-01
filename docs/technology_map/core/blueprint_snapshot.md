# Blueprint: State Capture & Replay Architecture

## 1. Architectural Overview
State persistence and deterministic recovery span four core headers: non-temporal `mmap` state freezing (`snapshot_manager.hpp`), asynchronous `io_uring` `O_DIRECT` snapshotting (`snapshot_engine.hpp`), linear journal replay (`replay_saga.hpp`), and relative pointer addressing (`offset_ptr.hpp`).

## 2. Core Components & API Quick-Reference
- **Non-Temporal State Freezer (`slabflux::core::snapshot_manager<Engine>`)** — [`snapshot_manager.hpp`](../../../include/slabflux/core/snapshot_manager.hpp):
  - `static void freeze(const Engine& engine, const char* path) noexcept` — Opens `path` (`O_RDWR | O_CREAT | O_CLOEXEC`), resizes via `ftruncate`, maps with `mmap(..., PROT_WRITE, MAP_SHARED | MAP_POPULATE, ...)`, streams `engine` via `_mm512_stream_si512` / `_mm256_stream_si256` (with scalar tail), issues `_mm_sfence()`, and schedules writeback via `msync(..., MS_ASYNC)`.
- **Asynchronous `io_uring` Snapshot Manager (`slabflux::compute::snapshot_manager<StateLogic>`)** — [`snapshot_engine.hpp`](../../../include/slabflux/core/snapshot_engine.hpp):
  - Requires `alignof(StateLogic) >= 4096` and `sizeof(StateLogic) % 512 == 0`.
  - Constructor opens `path` with `O_CREAT | O_RDWR | O_DIRECT | O_SYNC`, initializes `io_uring` with `IORING_SETUP_SQPOLL` (queue depth 16), and allocates a 2 MiB-rounded HugePage shadow buffer (`MAP_HUGETLB | MAP_HUGE_2MB`, with standard locked fallback) registered via `io_uring_register_buffers`.
  - `SLAB_HOT void async_snapshot(const StateLogic& live_state, uint64_t lsn) noexcept` — Reaps any completed CQE via `io_uring_peek_cqe` (returning early if a write is still in flight) and submits a 2-segment gathered write (`io_uring_prep_writev`) of `header_lsn_` (4096 bytes) + `live_state`.
  - `SLAB_COLD void restore(StateLogic& target_state)` — Reads `sizeof(StateLogic)` bytes from `fd_` at offset `sizeof(uint64_t)` via `::pread`.
- **Deterministic Replay (`slabflux::core::replay_saga<Payload>`)** — [`replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp):
  - `explicit replay_saga(slabflux::compute::vector_lane_256<64>& eng, sf_node_ctx& ctx)`
  - `void execute(const char* path, uint64_t target_lsn = 0)` — Maps the journal with `MAP_SHARED | MAP_POPULATE`, propagates each `wire_frame_lsn<Payload>` to `engine_.propagate(static_cast<int32_t>(frame.payload), frame.lsn)`, and commits `frame.lsn` in `context_` up to `target_lsn`.
- **Relative Pointer (`slabflux::core::offset_ptr<T>`)** — [`offset_ptr.hpp`](../../../include/slabflux/core/offset_ptr.hpp):
  - Stores `int64_t offset_` relative to `this` (`0` represents `nullptr`).
  - Methods: `set(T* raw_ptr) noexcept`, `get() const noexcept`, `operator->()`, `operator*()`.

## 3. Integration & Constraints
- **O_DIRECT Alignment (`snapshot_engine.hpp`)**: `StateLogic` must be at least 4096-byte aligned and a multiple of 512 bytes. `live_state` is passed directly to `io_uring_prep_writev`, so callers must keep it immutable (e.g., double-buffered) until the CQE completes.
- **Cache Bypass (`snapshot_manager.hpp`)**: Non-temporal stores avoid polluting L1/L2 caches during state capture.
- **ASLR Independence (`offset_ptr.hpp`)**: Relative offsets remain valid across process restarts and snapshot reloads as long as the relative layout within the slab is preserved.
- **Headers**:
  - [`include/slabflux/core/snapshot_manager.hpp`](../../../include/slabflux/core/snapshot_manager.hpp)
  - [`include/slabflux/core/snapshot_engine.hpp`](../../../include/slabflux/core/snapshot_engine.hpp)
  - [`include/slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp)
  - [`include/slabflux/core/offset_ptr.hpp`](../../../include/slabflux/core/offset_ptr.hpp)
