# Blueprint: replay_saga.hpp

**Header:** [`include/slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp)

## 1. Architectural Role
Provides deterministic state reconstruction from durable LSN-indexed journal files. By feeding historical `wire_frame_lsn<Payload>` records directly into the compute vector lane and node context, `replay_saga` reproduces live execution state bit-for-bit.

## 2. Core Components & API Quick-Reference
- **Class `replay_saga<Payload>`** (`namespace slabflux::core`):
  - `explicit replay_saga(slabflux::compute::vector_lane_256<64>& eng, sf_node_ctx& ctx)` — Binds the compute vector lane and commit context.
  - `void execute(const char* path, uint64_t target_lsn = 0)` — Maps the journal at `path`, iterates over all `wire_frame_lsn<Payload>` frames, calls `engine_.propagate(static_cast<int32_t>(frame.payload), frame.lsn)` and `context_.commit(frame.lsn)`, and stops early if `target_lsn > 0 && frame.lsn >= target_lsn`.

## 3. Integration & Constraints
- **Zero-Copy Journal Mapping**: Opens the journal with `O_RDONLY | O_CLOEXEC` and maps it with `mmap(..., PROT_READ, MAP_SHARED | MAP_POPULATE, ...)` to avoid per-frame `read()` syscalls and page-fault stalls during replay.
- **Frame Layout**: Expects the journal file to contain packed `wire_frame_lsn<Payload>` records (`total_frames = st.st_size / sizeof(wire_frame_lsn<Payload>)`) whose `payload` is convertible to `int32_t`.
- **Header**: [`include/slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp)
- **Related Blueprints**: [State Capture & Replay Architecture](blueprint_snapshot.md)
