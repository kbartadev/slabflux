# SlabFlux I/O: SHM Ingress ([`slabflux/io/shm_ingress.hpp`](../../../include/slabflux/io/shm_ingress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Receiving cross-process events via kernel IPC primitives (`read`, `recv`, pipes, or sockets) incurs syscall transitions and kernel-to-user copies, while naive shared-memory readers pay per-event atomic cursor updates and cache misses.
- **What It Is For & Where It Fits:** `slabflux::io::shm_ingress` is the reception half of SlabFlux's unidirectional shared-memory IPC framework. It polls a cross-process `slabflux::core::spsc_ring_conduit<EventType, Capacity>` mapped via `bridge::shm_bridge`, dispatches contiguous slices (`on_vector_batch`) or unrolled frames (`on_raw_frame`) directly to a downstream `PipelineLogic` handler in bursts of up to 32 events, and amortizes cursor updates with a single `consume_n`. Use it on the consumer side of a one-way cross-process shared-memory link.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Role in SlabFlux**: `shm_ingress` is the reception half of the shared memory IPC framework. It polls a cross-process `slabflux::core::spsc_ring_conduit<EventType, Capacity>` mapped via `slabflux::bridge::shm_bridge<EventType, Capacity>` and dispatches ingested events directly to `PipelineLogic` without syscalls or intermediate buffer copies.
- **Execution & Memory Model**: Functions as a zero-copy, zero-syscall drop-in ingress adapter. Caches the `spsc_ring_conduit` pointer (`wire_`) at construction time and processes bursts of up to 32 events per `poll()` call.
- **Concurrency Model**: Single-consumer wait-free polling against a remote producer in shared memory, with a single amortized `consume_n(burst_count)` update per burst.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename EventType, size_t Capacity, typename PipelineLogic> class alignas(64) shm_ingress`
- `bridge::shm_bridge<EventType, Capacity> bridge_`: Owns the shared memory segment (`creator` or `joiner`).
- `PipelineLogic& logic_`: Downstream handler implementing `on_vector_batch(...)` and/or `on_raw_frame(...)`.
- `slabflux::core::spsc_ring_conduit<EventType, Capacity>* wire_{nullptr}`: Cached pointer to `&bridge_.wire()`.
- `alignas(64) uint64_t full_drop_count_{0}`: Cache-line-aligned counter incremented when `logic_` rejects frames or batches.

## 3. Algorithms, Concurrency & Invariants
1. **Availability Check**: `poll()` reads `available = wire->available_to_peek()`. Returns immediately if `available == 0` (`SL_EXPECT_FALSE`). Clamps `burst_count` to `min(available, 32)`.
2. **Cursor & Boundary Check**: Computes `head_idx = wire->get_egress_cursor() & (Capacity - 1)` (requires `Capacity` to be a power of two).
3. **Linear Contiguous Path (`SL_EXPECT_TRUE(head_idx + burst_count <= Capacity)`)**:
   - Obtains `const EventType* __restrict__ curr_ev = wire->get_peek_slot(0)`.
   - If `logic_.on_vector_batch(curr_ev, burst_count)` is well-formed, dispatches the entire slice in one call; if it returns `false`, adds `burst_count` to `full_drop_count_`.
   - Otherwise, unrolls up to 32 iterations (`#pragma GCC unroll 32`), prefetching `curr_ev + 3` (`_MM_HINT_T0`) while `i + 3 < burst_count`, computing `len` as `curr_ev->payload_length + 8` (when `payload_length` exists) or `sizeof(EventType)`, calling `logic_.on_raw_frame(*curr_ev, len)`, incrementing `full_drop_count_` on `false`, and advancing `curr_ev++`.
4. **Wrap Path**: When the burst wraps past `Capacity`, iterates `0 .. burst_count - 1` using `wire->get_peek_slot(i)` and calls `logic_.on_raw_frame(*ev, len)`.
5. **Amortized Commit**: Calls `wire->consume_n(burst_count)` once at the end of `poll()`.

## 4. Public API & Signatures
- **Constructor**:
  ```cpp
  shm_ingress(const std::string& shm_name, ipc_role role, PipelineLogic& logic)
  ```
- **Hot-Path Poller**:
  ```cpp
  SLAB_HOT void poll() noexcept
  ```

## 5. Internal Dependencies
- [`slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
