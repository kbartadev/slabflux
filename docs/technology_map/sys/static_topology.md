# SlabFlux Sys: Static Topology ([`slabflux/sys/static_topology.hpp`](../../../include/slabflux/sys/static_topology.hpp))

## 1. Architectural Overview
Namespace: `slabflux::sys`

Runtime service discovery, DNS resolution, and dynamic configuration parsing introduce network I/O, heap allocations (`std::string`, `std::vector`), and non-deterministic startup failure modes during cluster initialization.

`static_topology` defines an explicit, compile-time physical cluster mapping ("the immutable map of the physical world") to avoid those costs. It encodes peer node identities, IPv4 addresses, ports, and cluster locality as a `constexpr` table (`peers`) of `peer_node` descriptors (`id`, `std::string_view ip`, `port`, `is_local_cluster`) stored in read-only static memory with zero runtime initialization or allocation cost. It serves as the fixed cluster peer directory for SlabFlux networking and cluster components when node addresses are known at build time and runtime discovery is undesired.

## 2. Data Structures, Memory Layout & Alignment

### `struct peer_node`
Plain aggregate descriptor for a single physical peer:

| Field | Type | Description |
| :--- | :--- | :--- |
| `id` | `uint16_t` | Unique numeric node identifier. |
| `ip` | `std::string_view` | Non-owning string view of the peer's IPv4 address. |
| `port` | `uint16_t` | Network port for peer communication. |
| `is_local_cluster` | `bool` | `true` if the peer resides within the local cluster; `false` otherwise. |

### `struct static_topology`
Compile-time container holding the static peer table:

| Member | Type | Value |
| :--- | :--- | :--- |
| `peers` | `static constexpr std::array<peer_node, 2>` | `{ {1, "10.0.0.1", 9000, true}, {2, "10.0.0.2", 9000, true} }` (Frankfurt A and Frankfurt B). |

No explicit `alignas` specifiers or `static_assert`s are present.

## 3. Algorithms, Concurrency & Invariants
- **Compile-Time Immutability**: `static_topology::peers` is `static constexpr`, placing the peer table in read-only static storage with zero runtime initialization cost and inherent thread-safety for concurrent reads.
- **Zero-Allocation Views**: `peer_node::ip` uses `std::string_view` backed by string literals, avoiding `std::string` heap allocations.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {

struct peer_node {
    uint16_t id;
    std::string_view ip;
    uint16_t port;
    bool is_local_cluster;
};

struct static_topology {
    static constexpr std::array<peer_node, 2> peers = {
        peer_node{1, "10.0.0.1", 9000, true}, // Frankfurt A
        peer_node{2, "10.0.0.2", 9000, true}  // Frankfurt B
    };
};

} // namespace slabflux::sys
```
