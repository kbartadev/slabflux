# SlabFlux I/O: SHM Egress ([`slabflux/io/shm_egress.hpp`](../../../include/slabflux/io/shm_egress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Pushing outbound events across process boundaries through kernel sockets or naive shared-memory writers introduces syscall latency, per-item atomic cursor updates, pointer-indirection overhead, and buffer-reclamation stalls.
- **What It Is For & Where It Fits:** `slabflux::io::shm_egress` is the transmission half of SlabFlux's unidirectional shared-memory IPC framework. It drains bursts of up to 32 `EventType*` pointers from an intra-process `ConduitType`, writes their payloads into a shared `slabflux::core::spsc_ring_conduit<EventType, Capacity>` managed by `bridge::shm_bridge`, returns consumed buffers to `PoolType`, and publishes the entire burst with a single `commit_n` update. Use it on the producer side of a one-way cross-process shared-memory link.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Role in SlabFlux**: `shm_egress` is the transmission half of the shared memory IPC framework. It drains outbound `EventType*` pointers from an intra-process `ConduitType`, writes their contents into a shared memory `spsc_ring_conduit<EventType, Capacity>`, and returns the source buffers to `PoolType`.
- **Execution & Memory Model**: Uses `bridge::shm_bridge<EventType, Capacity>` to map the shared memory conduit and caches `&bridge_.wire()` in `wire_` to avoid indirection in `poll()`. Supports both AVX-512 vectorized payload copies (`__AVX512F__`) and `std::memcpy` fallback.
- **Concurrency Model**: Single-producer lock-free reservation and amortized batch commit (`reserve_batch_space` / `commit_n`) on the shared `spsc_ring_conduit`.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename EventType, size_t Capacity, typename ConduitType, typename PoolType> class alignas(64) shm_egress`
- `ConduitType& tx_conduit_`: Source conduit providing outbound `EventType*` batches via `pop_batch`.
- `PoolType& mem_pool_`: Memory pool to which consumed `EventType*` buffers are returned.
- `bridge::shm_bridge<EventType, Capacity> bridge_`: Shared memory bridge managing the underlying `mmap` segment.
- `slabflux::core::spsc_ring_conduit<EventType, Capacity>* wire_{nullptr}`: Cached pointer to `&bridge_.wire()`.

## 3. Algorithms, Concurrency & Invariants
1. **Batch Pop & Amortized Reservation**:
   - `poll()` pops up to 32 pointers into `EventType* batch[32]` via `tx_conduit_.pop_batch(batch, 32)`.
   - If `count > 0` (`SL_EXPECT_TRUE`), calls `wire->reserve_batch_space(count)` once for the entire burst.
   - If `actual_reserved < count` (`SL_EXPECT_FALSE`) and `tx_conduit_.revert_batch(...)` is supported, reverts the unreserved tail `batch + actual_reserved` of length `count - actual_reserved`.
2. **Indirection Hoisting & Copy Paths**:
   - Computes `tail_idx = wire->get_ingress_cursor() & (Capacity - 1)` (requires power-of-two `Capacity`).
   - **Linear Contiguous Path (`SL_EXPECT_TRUE(tail_idx + actual_reserved <= Capacity)`)**:
     - Obtains `EventType* __restrict__ curr_dst = wire->get_reserved_slot(0)` and advances via `curr_dst++`.
     - Prefetches `batch[i + 1]` into L1 (`_MM_HINT_T0`) when `i + 1 < actual_reserved`.
     - If `src->payload_length` and `src->data` exist: performs register-header fusion (`*reinterpret_cast<uint64_t*>(curr_dst) = (static_cast<uint64_t>(src->connection_id) << 32) | src->payload_length`) and copies `payload_length` bytes using 64-byte `_mm512_loadu_si512` / `_mm512_storeu_si512` when `__AVX512F__` is defined, or `std::memcpy` otherwise.
     - Otherwise, copies `sizeof(EventType)` bytes via `std::memcpy`.
   - **Wrap Path**: Falls back to `wire->get_reserved_slot(i)` per item, copying `batch[i]->payload_length + offsetof(EventType, data)` bytes (when `payload_length` and `data` exist) or `sizeof(EventType)` bytes.
3. **Buffer Reclamation & Publication**:
   - If `mem_pool_.release_batch_no_publish(batch, actual_reserved)` exists, releases without publishing and then calls `mem_pool_.publish_free_tail()`; otherwise releases each item individually via `mem_pool_.release(batch[j])`.
   - Publishes the reserved slots to the remote consumer with a single `wire->commit_n(actual_reserved)`.

## 4. Public API & Signatures
- **Constructor**:
  ```cpp
  shm_egress(const std::string& shm_name, ipc_role role, ConduitType& tx_conduit, PoolType& pool)
  ```
- **Hot-Path Poller**:
  ```cpp
  SLAB_HOT void poll() noexcept
  ```

## 5. Internal Dependencies
- [`slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp)
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
- [`slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
