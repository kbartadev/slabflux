# Blueprint: shm_egress.hpp

**Header:** [`include/slabflux/io/shm_egress.hpp`](../../../include/slabflux/io/shm_egress.hpp)

## 1. Architectural Role
`shm_egress` is a unidirectional shared-memory IPC egress node in `namespace slabflux::io`. It drains outbound `EventType*` pointers from a local `ConduitType` in bursts of up to 32, copies payloads into a cross-process `slabflux::bridge::shm_bridge<EventType, Capacity>` ring, releases the source buffers back to `PoolType`, and commits the batch to the shared `spsc_ring_conduit`.

## 2. Core Components & API Quick-Reference

- **Class `alignas(64) shm_egress<EventType, Capacity, ConduitType, PoolType>`**:
  - **Constructor**:
    `shm_egress(const std::string& shm_name, ipc_role role, ConduitType& tx_conduit, PoolType& pool)`
    Constructs `bridge::shm_bridge<EventType, Capacity>(shm_name, role)` and caches `wire_ = &bridge_.wire()`.
  - **`SLAB_HOT void poll() noexcept`**:
    1. Pops up to `32` `EventType*` items via `tx_conduit_.pop_batch(batch, 32)`.
    2. Reserves space in the shared ring once per burst: `wire->reserve_batch_space(count)`. If `actual_reserved < count` and `tx_conduit_.revert_batch(...)` is supported, reverts the unreserved tail.
    3. **Linear path** (`(wire->get_ingress_cursor() & (Capacity - 1)) + actual_reserved <= Capacity`):
       - Prefetches `batch[i + 1]` with `_MM_HINT_T0`.
       - When `EventType` exposes `payload_length` and `data`, packs `(connection_id << 32) | payload_length` in a single 64-bit write and copies `data` using `_mm512_storeu_si512` / `_mm512_loadu_si512` (when `__AVX512F__` is defined) or `std::memcpy`. Otherwise copies `sizeof(EventType)` bytes.
    4. **Wrap path**: falls back to `wire->get_reserved_slot(i)` and `std::memcpy`.
    5. **Pool reclamation**: if `mem_pool_` provides `release_batch_no_publish(batch, actual_reserved)`, calls it followed by `mem_pool_.publish_free_tail()`; otherwise calls `mem_pool_.release(batch[j])` per item.
    6. Publishes all written slots to the consumer with `wire->commit_n(actual_reserved)`.

## 3. Integration & Constraints
- **Capacity Requirement**: `Capacity` must be a power of two (required by `spsc_ring_conduit` and the `Capacity - 1` bitmask).
- **Conduit & Pool Contracts**: `ConduitType` must provide `pop_batch(EventType**, size_t)` (and optionally `revert_batch(EventType**, size_t)`). `PoolType` must provide either `release_batch_no_publish` + `publish_free_tail` or `release(EventType*)`.
- **AVX-512 Over-Read/Over-Write Margin**: On the `__AVX512F__` linear path, `for (size_t v = 0; v < (bytes + 63) / 64; ++v)` rounds the copy up to 64-byte chunks, so `EventType::data` buffers must have 64-byte tail padding to avoid out-of-bounds reads/writes.
- **Header & Dependencies**: [`include/slabflux/io/shm_egress.hpp`](../../../include/slabflux/io/shm_egress.hpp), [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp), [`include/slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp), [`include/slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp).
