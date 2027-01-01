# SlabFlux Dist: Discovery Beacon

**Header:** [`include/slabflux/dist/discovery_beacon.hpp`](../../../include/slabflux/dist/discovery_beacon.hpp)  
**Namespace:** `slabflux::dist`

## 1. Architectural Overview
Nodes joining or operating concurrently in a distributed cluster must advertise their identity and verify wire and data schema compatibility before exchanging state frames, and relying on dynamic reflection, string-based negotiation, or heap-allocated discovery messages introduces latency and failure modes. `discovery_beacon.hpp` defines cluster presence signaling primitives—specifically the stack-allocated, `noexcept` `beacon_payload` structure (`node_id`, `schema_hash`, `build_id`, `uptime_ns`) and the `broadcast_identity()` primitive (currently a stub in the header)—which are intended to be pulsed periodically by the Clock Node to advertise node identity and active schema compatibility across the cluster.

## 2. Data Structures & Memory Layout
- **`struct beacon_payload`**:
  - `uint16_t node_id` — Unique identifier of the broadcasting cluster node.
  - `uint64_t schema_hash` — Hash of the node's active data/wire schema for compatibility verification.
  - `char build_id[32]` — Fixed-width build identifier buffer.
  - `uint64_t uptime_ns` — Node uptime in nanoseconds.

## 3. Algorithms & Invariants
- **Identity Broadcast (`broadcast_identity`)**:
  - Constructs a `beacon_payload` on the stack and assigns `p.node_id = id` and `p.schema_hash = schema`.
  - **Current Implementation Status**: `broadcast_identity` is currently a stub; `build_id` and `uptime_ns` are left uninitialized and network transmission is marked by `// Broadcast via stack...`.
- **Exception Safety**: Marked `noexcept` with no dynamic memory allocation.

## 4. Public API & Usage
```cpp
namespace slabflux::dist {
    struct beacon_payload {
        uint16_t node_id;
        uint64_t schema_hash;
        char build_id[32];
        uint64_t uptime_ns;
    };

    inline void broadcast_identity(uint16_t id, uint64_t schema) noexcept;
}
```

## 5. Headers & Related Docs
- Header: [`include/slabflux/dist/discovery_beacon.hpp`](../../../include/slabflux/dist/discovery_beacon.hpp)
- Dependencies: [`include/slabflux/sys/binary_seal.hpp`](../../../include/slabflux/sys/binary_seal.hpp)
- Related Docs: [`dist.index.md`](./dist.index.md), [`blueprint_dist.md`](./blueprint_dist.md), [`node_directory.md`](./node_directory.md)
