# SlabFlux NET: Mesh Router ([`slabflux/net/mesh_router.hpp`](../../../include/slabflux/net/mesh_router.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Dynamic routing tables built on `std::unordered_map`, mutex-protected registries, or branching `if`/`switch` dispatchers introduce pointer chasing, lock contention, and branch misprediction penalties on every cross-node event. Bounds-checking branches for invalid node IDs can also stall the CPU pipeline on hot-path dispatch.
- **What It Is For & Where It Fits:** Implements an `O(1)` lock-free event switch (`mesh_router`) that maps `target_node_id` directly into a flat array of `network_conduit` pointers, using a branchless `CMOV`-friendly index clamp to divert out-of-range IDs to `black_hole_conduit_`. Used by `failover_orchestrator` and mesh topology layers to fan out `RoutableEvent`s to per-node conduits. Use this component when dispatching events across a bounded set of known node IDs (`0..MaxNodes-1`) with zero allocation and zero branching.

## 1. Architectural Overview
Namespace: `slabflux::net`

`mesh_router.hpp` implements an `O(1)` deterministic node-to-node event distributor (switch). It maps `target_node_id` values directly to `network_conduit` pointers in a flat routing table, using a branchless conditional index to redirect out-of-range targets to a static black-hole conduit without pipeline stalls.

## 2. Concepts, Data Structures & Memory Layout

### `concept RoutableEvent`
Constrains `Event` to satisfy `slabflux::net::ConduitEvent<Event>` and expose a `target_node_id` field convertible to `uint16_t`:
```cpp
template <typename Event>
concept RoutableEvent = slabflux::net::ConduitEvent<Event> && requires(Event ev) {
    { ev.target_node_id } -> std::convertible_to<uint16_t>;
};
```

### `class mesh_router<Event, MaxNodes, ConduitCapacity>`
| Member | Type | Purpose |
| :--- | :--- | :--- |
| `routes_` | `std::array<slabflux::net::network_conduit<Event, ConduitCapacity>*, MaxNodes + 1>` | Flat `O(1)` routing table; index `MaxNodes` is reserved for the black-hole fallback |
| `black_hole_conduit_` | `slabflux::net::network_conduit<Event, 2>` | Minimal-capacity sink conduit for dropping out-of-range events |

## 3. Algorithms & Invariants
- **Initialization**: `mesh_router()` fills all `MaxNodes + 1` entries of `routes_` with `&black_hole_conduit_`.
- **Route Binding (`bind_route`)**: When `SL_EXPECT_TRUE(node_id < MaxNodes)`, stores `&conduit` at `routes_[node_id]`.
- **Route Unbinding (`unbind_route`)**: When `SL_EXPECT_TRUE(node_id < MaxNodes)`, sets `routes_[node_id] = nullptr`. Note that `unbind_route()` sets `nullptr` rather than `&black_hole_conduit_`, so dispatching to an unbound `node_id < MaxNodes` without rebinding would dereference `nullptr`.
- **Branchless Hot-Path Dispatch (`on`)**:
  1. Reads `target = raw_ev.target_node_id`.
  2. Computes `safe_target = (target < MaxNodes) ? target : MaxNodes` (compiles to a single `CMOV` instruction).
  3. Invokes `routes_[safe_target]->push(&raw_ev)` with zero locks and zero copying.

## 4. Public API & Signatures
```cpp
namespace slabflux::net {

template <typename Event>
concept RoutableEvent = slabflux::net::ConduitEvent<Event> && requires(Event ev) {
    { ev.target_node_id } -> std::convertible_to<uint16_t>;
};

template <RoutableEvent Event, size_t MaxNodes, size_t ConduitCapacity = 1024>
class mesh_router {
public:
    mesh_router();
    void bind_route(uint16_t node_id, slabflux::net::network_conduit<Event, ConduitCapacity>& conduit) noexcept;
    void unbind_route(uint16_t node_id) noexcept;
    SLAB_FORCE_INLINE void on(Event& raw_ev) noexcept;
};

}
```

## 5. Internal Dependencies
- [`slabflux/net/network_conduit.hpp`](../../../include/slabflux/net/network_conduit.hpp) — Provides `slabflux::net::ConduitEvent` and `slabflux::net::network_conduit`.
