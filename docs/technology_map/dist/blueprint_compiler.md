# Blueprint: Distributed Sequencing, Discovery, Routing & Saga Orchestration

**Headers:** [`causal_sequencer.hpp`](../../../include/slabflux/dist/causal_sequencer.hpp), [`discovery_beacon.hpp`](../../../include/slabflux/dist/discovery_beacon.hpp), [`distributed_mesh_router.hpp`](../../../include/slabflux/dist/distributed_mesh_router.hpp), [`durable_saga_orchestrator.hpp`](../../../include/slabflux/dist/durable_saga_orchestrator.hpp)

## 1. Architectural Role
The `slabflux::dist` subsystem implements deterministic packet resequencing, cluster presence signaling, flat O(1) node health routing, and durable transaction commit/abort markers across distributed nodes.

## 2. Core Components & API Quick-Reference

### `causal_sequencer.hpp` (`slabflux::dist`)
- `struct network_packet { uint64_t lsn{0}; };`
- `class causal_sequencer`:
  - Fixed window: `WINDOW_SIZE = 2048`, `MASK = 2047`, `BITMASK_COUNT = 32` (`uint64_t` bitmasks).
  - `alignas(64) std::array<network_packet*, 2048> slots_` and `alignas(64) std::array<uint64_t, 32> presence_masks_`.
  - `network_packet* push_and_align(network_packet* p) noexcept` — returns `p` immediately if `p->lsn == next_expected_lsn_` (advancing `next_expected_lsn_`); otherwise buffers `p` if `lsn` is within `[next_expected_lsn_ + 1, next_expected_lsn_ + 2047]` and returns `nullptr`.
  - `network_packet* poll_ready() noexcept` — checks `presence_masks_` for `next_expected_lsn_` and pops one contiguous packet if present.
  - `size_t poll_batch(network_packet** out_batch, size_t max_count) noexcept` — uses `__builtin_ctzll(~current_mask)` to drain contiguous buffered packets up to `max_count`.

### `discovery_beacon.hpp` (`slabflux::dist`)
- `struct beacon_payload { uint16_t node_id; uint64_t schema_hash; char build_id[32]; uint64_t uptime_ns; };`
- `inline void broadcast_identity(uint16_t id, uint64_t schema) noexcept` — populates `beacon_payload` (`node_id`, `schema_hash`); network send is currently a stub comment.

### `distributed_mesh_router.hpp` (`slabflux::dist`)
- `struct remote_node_endpoint { uint16_t node_id; std::string ip_address; uint16_t port; bool is_healthy{false}; uint64_t last_heartbeat_ms{0}; };`
- `class mesh_orchestrator`:
  - `std::array<remote_node_endpoint, 65536> cluster_map_` — direct `uint16_t` indexed lookup table.
  - `alignas(64) std::array<uint64_t, 1024> healthy_route_mask_` — 64K-bit presence mask.
  - `void on_node_failure(uint16_t node_id)` — marks `cluster_map_[node_id].is_healthy = false` and clears the node's bit via `__atomic_and_fetch(..., __ATOMIC_RELEASE)`.

### `durable_saga_orchestrator.hpp` (`slabflux::dist`)
- `enum class saga_status : uint8_t { pending, committed, aborted };`
- `struct alignas(64) saga_context { uint64_t saga_id; saga_status status; uint64_t start_time_ns; char padding[47]; };`
- `template<typename JournalType> class saga_manager`:
  - `explicit saga_manager(JournalType& j) noexcept`
  - `void commit_global_state(uint64_t saga_id) noexcept` / `void abort_global_state(uint64_t saga_id) noexcept` — issues `std::atomic_thread_fence(std::memory_order_release)`, reserves a slot via `persistence_.reserve_slot()`, writes `saga_id`, `status`, and `__rdtsc()` into `start_time_ns`, then calls `persistence_.commit_slot()`.

## 3. Integration & Constraints
- **Sequencer Bounds**: `causal_sequencer` silently drops packets outside `[next_expected_lsn_, next_expected_lsn_ + 2048)` and is non-thread-safe (single-consumer/single-sequencer design).
- **Journal Contract**: `saga_manager<JournalType>` requires `reserve_slot()` (returning a pointer to a `saga_context`-compatible struct) and `commit_slot()`.
- **Headers & Sibling Docs**:
  - [`causal_sequencer.hpp`](../../../include/slabflux/dist/causal_sequencer.hpp) ([`causal_sequencer.md`](./causal_sequencer.md), [`causal_sequencer_foundation.md`](./causal_sequencer_foundation.md))
  - [`discovery_beacon.hpp`](../../../include/slabflux/dist/discovery_beacon.hpp) ([`discovery_beacon.md`](./discovery_beacon.md))
  - [`distributed_mesh_router.hpp`](../../../include/slabflux/dist/distributed_mesh_router.hpp) ([`distributed_mesh_router.md`](./distributed_mesh_router.md))
  - [`durable_saga_orchestrator.hpp`](../../../include/slabflux/dist/durable_saga_orchestrator.hpp) ([`durable_saga_orchestrator.md`](./durable_saga_orchestrator.md))
