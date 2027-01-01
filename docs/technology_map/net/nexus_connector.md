# SlabFlux Net: Nexus Connector ([`slabflux/net/nexus_connector.hpp`](../../../include/slabflux/net/nexus_connector.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard network ingestion pipelines copy incoming frames out of NIC/socket buffers into heap-allocated objects, branch on whether a sequence number is already assigned, acquire locks to insert into an ordered queue (e.g., `std::map` or priority queue) for out-of-order packets, and perform separate serialization/writes to a durability log. Each copy, lock, and mispredicted branch degrades deterministic ingestion latency.
- **What It Is For & Where It Fits:** `nexus_connector` is the hot-path ingestion bridge between raw inbound `wire_frame_lsn<Payload>` frames in durable journal memory and SlabFlux's execution engine. It collaborates with `core::sf_node_ctx` (branchless LSN reservation and commit tracking), `io::durable_journal` (in-place slot commit), `core::hole_puncher` ($O(1)$ out-of-order sequence restoration), and `compute::vector_lane_256<64>` (SIMD payload propagation). Use it on the Nexus ingress path when inbound frames must be sequenced, durably committed in place, causally ordered, and dispatched to the vector compute lane without intermediate copies.

## 1. Architectural Overview
**Namespace:** `slabflux::net`

`nexus_connector` bridges raw inbound `wire_frame_lsn<Payload>` frames with SlabFlux's durability journal, out-of-order gap engine (`hole_puncher`), and SIMD compute lane (`vector_lane_256<64>`). It assigns missing LSNs branchlessly, commits the in-place journal slot, restores causal order in $O(1)$ via `gap_engine_`, and propagates ordered payloads into the vector engine.

- **Execution Model:** Inline hot-path ingestion (`on_raw_frame`, `noexcept`). Replication scattering is noted as occurring at the Nexus Node level via `io_uring`.
- **Memory Model:** Operates in-place on `wire_frame_lsn<Payload>*` frames already residing in the durable journal's physical memory.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename Payload, size_t WindowSize> class nexus_connector`
| Member | Type | Description |
|---|---|---|
| `context_` | `core::sf_node_ctx&` | Reference to the node context for LSN reservation and commit tracking. |
| `gap_engine_` | `core::hole_puncher<Payload, WindowSize>` | $O(1)$ sequence-order restoration engine. |
| `journal_` | `io::durable_journal<Payload>` | Durable journal instance opened at `journal_path`. |
| `engine_` | `compute::vector_lane_256<64>&` | Reference to the 256-bit SIMD compute lane engine. |

## 3. Algorithms, Concurrency & Invariants

1. **Branchless Sequence Assignment (`on_raw_frame`):**
   - Computes `is_zero_mask = (frame->lsn == 0) ? 0xFFFFFFFFFFFFFFFFULL : 0` and assigns `frame->lsn |= (context_.reserve_next() & is_zero_mask)`, avoiding a conditional branch on `frame->lsn == 0`.
   - Note: `context_.reserve_next()` is evaluated unconditionally before masking.

2. **In-Place Journal Commit:**
   - Calls `journal_.commit_slot()` to mark the physical journal slot ready for background OS flushing without copying the frame.

3. **Order Restoration & Vector Lane Propagation:**
   - Inserts `(frame->lsn, frame->payload)` into `gap_engine_`.
   - If `gap_engine_.insert(...)` returns `true`, calls `gap_engine_.flush_ready(...)` with a lambda that:
     1. Calls `engine_.propagate(static_cast<float>(p), lsn)`.
     2. Commits the LSN via `context_.commit(lsn)`.

## 4. Public API & Signatures
```cpp
template<typename Payload, size_t WindowSize>
class nexus_connector {
public:
    nexus_connector(core::sf_node_ctx& ctx,
                    compute::vector_lane_256<64>& eng,
                    const char* journal_path);

    inline void on_raw_frame(wire_frame_lsn<Payload>* frame) noexcept;
};
```
- **`nexus_connector(ctx, eng, journal_path)`**: Initializes `context_`, `engine_`, and opens `journal_` at `journal_path`.
- **`on_raw_frame(frame)`**: Assigns an LSN if `frame->lsn == 0`, commits the journal slot, inserts into `gap_engine_`, and flushes ready payloads to `engine_` and `context_`. Marked `noexcept`.

## 5. Internal Dependencies
- [`slabflux/compute/vector_lane_256.hpp`](../../../include/slabflux/compute/vector_lane_256.hpp)
- Relative includes: `"wire_frame_lsn.hpp"`, `../core/hole_puncher.hpp`, `../core/sf_node_ctx.hpp`, `../io/durable_journal.hpp`, `../compute/vector_lane_engine.hpp`
