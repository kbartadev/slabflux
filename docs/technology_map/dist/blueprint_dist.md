# Blueprint: Distributed Mesh Architecture

**Headers:** [`causal_sequencer.hpp`](../../../include/slabflux/dist/causal_sequencer.hpp), [`discovery_beacon.hpp`](../../../include/slabflux/dist/discovery_beacon.hpp), [`distributed_mesh_router.hpp`](../../../include/slabflux/dist/distributed_mesh_router.hpp), [`durable_saga_orchestrator.hpp`](../../../include/slabflux/dist/durable_saga_orchestrator.hpp)

## 1. Architectural Role
The `slabflux::dist` layer provides deterministic out-of-order packet resequencing, node presence payloads, O(1) bitmask-backed cluster routing, and durable saga state-transition logging.

## 2. Core Components & API Quick-Reference

### `causal_sequencer` ([`causal_sequencer.hpp`](../../../include/slabflux/dist/causal_sequencer.hpp))
- `struct network_packet { uint64_t lsn{0}; };`
- `class causal_sequencer` (`WINDOW_SIZE = 2048`, `BITMASK_COUNT = 32`, `alignas(64)` slot and presence-mask arrays):
  - `network_packet* push_and_align(network_packet* p) noexcept` — fast-paths in-order `lsn == next_expected_lsn_`, otherwise buffers future packets within `+2048` and returns `nullptr`.
  - `network_packet* poll_ready() noexcept` — O(1) single-packet drain from `slots_` using `presence_masks_`.
  - `size_t poll_batch(network_packet** out_batch, size_t max_count) noexcept` — drains contiguous ready packets using `__builtin_ctzll`.

### `discovery_beacon` ([`discovery_beacon.hpp`](../../../include/slabflux/dist/discovery_beacon.hpp))
- `struct beacon_payload { uint16_t node_id; uint64_t schema_hash; char build_id[32]; uint64_t uptime_ns; };`
- `inline void broadcast_identity(uint16_t id, uint64_t schema) noexcept` — constructs `beacon_payload` with `node_id` and `schema_hash` (network transmission is currently a stub).

### `mesh_orchestrator` ([`distributed_mesh_router.hpp`](../../../include/slabflux/dist/distributed_mesh_router.hpp))
- `struct remote_node_endpoint { uint16_t node_id; std::string ip_address; uint16_t port; bool is_healthy{false}; uint64_t last_heartbeat_ms{0}; };`
- `class mesh_orchestrator` — flat `std::array<remote_node_endpoint, 65536> cluster_map_` paired with `alignas(64) std::array<uint64_t, 1024> healthy_route_mask_`.
- `void on_node_failure(uint16_t node_id)` — sets `is_healthy = false` and atomically clears the node's bit in `healthy_route_mask_` via `__atomic_and_fetch(..., __ATOMIC_RELEASE)`.

### `saga_manager` ([`durable_saga_orchestrator.hpp`](../../../include/slabflux/dist/durable_saga_orchestrator.hpp))
- `enum class saga_status : uint8_t { pending, committed, aborted };`
- `struct alignas(64) saga_context { uint64_t saga_id; saga_status status; uint64_t start_time_ns; char padding[47]; };`
- `template<typename JournalType> class saga_manager`:
  - `explicit saga_manager(JournalType& j) noexcept`
  - `void commit_global_state(uint64_t saga_id) noexcept` / `void abort_global_state(uint64_t saga_id) noexcept` — issues `std::atomic_thread_fence(std::memory_order_release)`, reserves a journal slot (`persistence_.reserve_slot()`), records `saga_id`, `status`, and `__rdtsc()`, and commits (`persistence_.commit_slot()`).

## 3. Integration & Constraints
- **Fixed Window**: `causal_sequencer` buffers up to `2048` packets ahead of `next_expected_lsn_`; packets with `lsn < next_expected_lsn_` or `>= next_expected_lsn_ + 2048` are ignored.
- **No Heap on Hot Path**: `causal_sequencer`, `mesh_orchestrator` bit-clearing, and `saga_manager` operate without dynamic allocations (`remote_node_endpoint` holds `std::string ip_address` for control-plane metadata).
- **Headers & Sibling Docs**:
  - [`causal_sequencer.hpp`](../../../include/slabflux/dist/causal_sequencer.hpp) ([`causal_sequencer.md`](./causal_sequencer.md), [`causal_sequencer_foundation.md`](./causal_sequencer_foundation.md))
  - [`discovery_beacon.hpp`](../../../include/slabflux/dist/discovery_beacon.hpp) ([`discovery_beacon.md`](./discovery_beacon.md))
  - [`distributed_mesh_router.hpp`](../../../include/slabflux/dist/distributed_mesh_router.hpp) ([`distributed_mesh_router.md`](./distributed_mesh_router.md))
  - [`durable_saga_orchestrator.hpp`](../../../include/slabflux/dist/durable_saga_orchestrator.hpp) ([`durable_saga_orchestrator.md`](./durable_saga_orchestrator.md))
  - [`foundation_dist.md`](./foundation_dist.md), [`dist.index.md`](./dist.index.md)
