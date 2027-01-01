# SlabFlux Core: Replay Saga ([`slabflux/core/replay_saga.hpp`](../../../include/slabflux/core/replay_saga.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Rebuilding deterministic state after a crash or restart by issuing per-record `read()` system calls over a durable journal incurs repeated user/kernel context switches, page-cache copies, and unpredictable I/O latency. Without synchronized sequence-number tracking during recovery, replayed state can also diverge from the node's committed LSN horizon.
- **What It Is For & Where It Fits:** `slabflux::core::replay_saga<Payload>` is the crash-recovery and deterministic state-reconstruction engine in `slabflux::core`. It memory-maps a journal of `wire_frame_lsn<Payload>` records via `mmap(..., MAP_SHARED | MAP_POPULATE, ...)` and streams each frame's payload into `slabflux::compute::vector_lane_256<64>` while advancing `sf_node_ctx::commit(frame.lsn)`. Engineers invoke `replay_saga::execute` during node startup or recovery before live traffic resumes, optionally stopping at a specific `target_lsn`.

## 1. Architectural Overview
`slabflux::core::replay_saga<Payload>` is a deterministic state reconstruction engine. To recover exact internal state after a crash or restart, `replay_saga` memory-maps a durable journal file of `wire_frame_lsn<Payload>` records and sequentially replays them through a `slabflux::compute::vector_lane_256<64>` compute engine while advancing the committed horizon in `sf_node_ctx`.

By replacing per-frame `read()` system calls with a single zero-copy `mmap(..., MAP_SHARED | MAP_POPULATE, ...)` mapping, the replay path avoids syscall overhead and streams contiguous 64-byte-aligned frames directly from mapped pages.

## 2. Data Structures, Memory Layout & Alignment
`replay_saga` is parameterized on `typename Payload` and stores two non-owning references:

```cpp
template<typename Payload>
class replay_saga {
private:
    slabflux::compute::vector_lane_256<64>& engine_;
    sf_node_ctx& context_;
```

- `engine_`: Reference to the 256-bit SIMD compute lane (`vector_lane_256<64>`) into which replayed payloads are propagated.
- `context_`: Reference to the node's `sf_node_ctx` LSN tracking context, updated as frames are replayed.
- Mapped journal frames are interpreted as an array of `const wire_frame_lsn<Payload>` elements, with `total_frames = st.st_size / sizeof(wire_frame_lsn<Payload>)`.

## 3. Algorithms, Concurrency & Invariants
### Execution Flow (`execute`)
1. **File Open & Stat**: Opens the journal file at `path` with `O_RDONLY | O_CLOEXEC`. If `open()` fails (`fd < 0`), logs a debug message to `std::cerr` and returns early. Calls `fstat(fd, &st)`; if `fstat` fails or `st.st_size == 0`, closes `fd` and returns.
2. **Zero-Copy Mapping**: Maps the entire file with `mmap(nullptr, st.st_size, PROT_READ, MAP_SHARED | MAP_POPULATE, fd, 0)` to pre-fault page tables. If `mapped_data == MAP_FAILED`, closes `fd` and returns.
3. **Deterministic Replay Loop**:
   - Casts `mapped_data` to `const wire_frame_lsn<Payload>*`.
   - For each frame `i` in `[0, total_frames)`:
     - Calls `engine_.propagate(static_cast<int32_t>(frame.payload), frame.lsn)` for bit-perfect integer propagation.
     - Advances the committed horizon via `context_.commit(frame.lsn)`.
     - Increments the replayed frame counter `count`.
     - If `target_lsn > 0 && frame.lsn >= target_lsn`, breaks out of the loop early.
4. **Cleanup**: Logs the replayed frame count to `std::cout`, unmaps `mapped_data` via `munmap`, and closes `fd`.

### Concurrency & Edge Cases
- Designed for single-threaded recovery/replay before live traffic resumes; `context_.commit(frame.lsn)` issues a `memory_order_release` store to `committed_lsn`.
- Any trailing bytes smaller than `sizeof(wire_frame_lsn<Payload>)` are ignored by integer division in `total_frames`.
- `Payload` must be explicitly convertible to `int32_t`.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    template<typename Payload>
    class replay_saga {
    public:
        explicit replay_saga(slabflux::compute::vector_lane_256<64>& eng, sf_node_ctx& ctx);
        void execute(const char* path, uint64_t target_lsn = 0);
    };
}
```

- `replay_saga(eng, ctx)`: Binds the replay engine to an existing `vector_lane_256<64>` instance and `sf_node_ctx`.
- `execute(path, target_lsn = 0)`: Replays events from the durable journal file at `path`. When `target_lsn == 0`, replays all complete frames in the file; when `target_lsn > 0`, stops immediately after replaying the first frame whose `frame.lsn >= target_lsn`.

## 5. Internal Dependencies
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
- [`slabflux/compute/vector_lane_256.hpp`](../../../include/slabflux/compute/vector_lane_256.hpp)
- [`slabflux/core/sf_node_ctx.hpp`](../../../include/slabflux/core/sf_node_ctx.hpp)
