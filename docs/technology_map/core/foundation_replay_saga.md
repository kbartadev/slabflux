# Foundation: replay_saga.hpp

**Header:** [`include/slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp)

## 1. Theoretical & Hardware Foundation

Deterministic event replay reconstructs in-memory engine state from an append-only durable journal without re-invoking external I/O or non-deterministic scheduling:

- **Zero-Copy Memory-Mapped Journal Ingestion:** Reading fixed-size log frames via per-record `read()` system calls incurs repeated kernel/user-space context switches and data copies. Mapping the entire journal read-only with `mmap(..., PROT_READ, MAP_SHARED | MAP_POPULATE, ...)` exposes the file directly in the process virtual address space. `MAP_POPULATE` pre-faults page table entries at map time, eliminating minor page-fault latency spikes during the linear replay loop.
- **Deterministic State Machine Progression:** Each frame carries a monotonically ordered Log Sequence Number (`lsn`) and a `Payload`. Replaying frames sequentially into the execution engine (`propagate`) and advancing the committed sequence horizon (`commit`) reproduces the exact state trajectory up to an optional target `lsn`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp)
- **Primary Template:** `slabflux::core::replay_saga<Payload>`
  - **Dependencies:** Holds references to `slabflux::compute::vector_lane_256<64>& engine_` and `sf_node_ctx& context_`, and processes `wire_frame_lsn<Payload>` records.
  - **`execute(const char* path, uint64_t target_lsn = 0)`:**
    1. Opens `path` with `open(path, O_RDONLY | O_CLOEXEC)` and queries size via `fstat`.
    2. Maps the journal via `mmap(nullptr, st.st_size, PROT_READ, MAP_SHARED | MAP_POPULATE, fd, 0)`.
    3. Casts the mapped region to `const wire_frame_lsn<Payload>*` and computes `total_frames = st.st_size / sizeof(wire_frame_lsn<Payload>)`.
    4. Iterates linearly over each frame, calling `engine_.propagate(static_cast<int32_t>(frame.payload), frame.lsn)` and `context_.commit(frame.lsn)`.
    5. Terminates early if `target_lsn > 0 && frame.lsn >= target_lsn`, then unmaps and closes the descriptor.

## 3. References

1. **Kreps, J.** (2014). *The Log: What every software engineer should know about real-time data's unifying abstraction*. LinkedIn.
2. **Lamport, L.** (1978). *Time, Clocks, and the Ordering of Events in a Distributed System*. (Replay consistency and state machines).
