# SlabFlux Dist: Distributed Mesh Router ([`slabflux/dist/distributed_mesh_router.hpp`](../../../include/slabflux/dist/distributed_mesh_router.hpp))

## 1. Architectural Overview
Namespace: `slabflux::dist`

Standard cluster routing tables built on `std::unordered_map` or linear scans over endpoint arrays suffer from hash computation overhead, pointer indirection, cache misses, and lock contention when concurrent readers check node health or fail over routes. `distributed_mesh_router.hpp` (`mesh_orchestrator`) replaces hash-based node directories with a flat 65,536-entry `cluster_map_` indexed directly by 16-bit `node_id` and a 64-byte cache-line-aligned 64K-bit `healthy_route_mask_`. Tracking remote node endpoints, connection health, and heartbeat metadata, it enables the network and mesh layer (`slabflux/mesh/causal_mesh.hpp`) to perform O(1) endpoint lookups, atomic release-semantics failure eviction (`on_node_failure`), and fast healthy-route discovery via hardware `TZCNT` without hash-table lookups or struct-array iteration.

## 2. Data Structures, Memory Layout & Alignment
- **`struct remote_node_endpoint`**
  - `uint16_t node_id` — 16-bit node identifier.
  - `std::string ip_address` — Endpoint IP address.
  - `uint16_t port` — Endpoint port number.
  - `bool is_healthy{false}` — Health flag for the remote endpoint.
  - `uint64_t last_heartbeat_ms{0}` — Timestamp of the last received heartbeat in milliseconds.
- **`class mesh_orchestrator`**
  - `std::array<remote_node_endpoint, 65536> cluster_map_{}` — Flat 64K lookup table indexed directly by `uint16_t` `node_id`, replacing `unordered_map` with zero hashing overhead.
  - `alignas(64) std::array<uint64_t, 1024> healthy_route_mask_{}` — 64-byte cache-line-aligned 64K-bit (8 KB) presence mask covering all `65536` node IDs (`1024 * 64` bits).

## 3. Algorithms, Concurrency & Invariants
- **O(1) Node Lookup & Bit-Routing Mask:** Because `node_id` is a `uint16_t`, `cluster_map_` maps every possible node ID directly in O(1), while `healthy_route_mask_` packs health bits into 1024 `uint64_t` words so the network layer can locate alternative healthy routes via hardware `TZCNT` without scanning `remote_node_endpoint` structs.
- **Atomic Failure Eviction (`on_node_failure`):**
  - Sets `cluster_map_[node_id].is_healthy = false`.
  - Atomically clears bit `node_id % 64` in `healthy_route_mask_[node_id / 64]` using `__atomic_and_fetch(..., ~(1ULL << (node_id % 64)), __ATOMIC_RELEASE)` so concurrent readers observe the route removal with release semantics.

## 4. Public API & Signatures
- `struct remote_node_endpoint`
- `class mesh_orchestrator`
  - `void on_node_failure(uint16_t node_id)`

## 5. Internal Dependencies
- [`slabflux/mesh/causal_mesh.hpp`](../../../include/slabflux/mesh/causal_mesh.hpp)
