# Foundation: Causal Ingress Router ([`slabflux/mesh/causal_ingress_router.hpp`](../../../include/slabflux/mesh/causal_ingress_router.hpp))

## 1. Architectural Overview
Connecting network ingress directly to compute engines without a dedicated routing boundary couples wire-frame memory management (`mesh::wire_frame<EventType>`) to application logic and leaves no structured seam for causal sequence enforcement, NACK emission, or out-of-order frame parking.

In `slabflux::mesh`, `causal_ingress_router` acts as the O(1) wait-free ingress boundary between incoming mesh `wire_frame` buffers and the deterministic compute `Engine` (`engine_.process(...)`), owned and wired by the runtime environment (`slabflux/rte/environment.hpp`). Implemented as an `alignas(64)` class holding references to the compute `Engine`, network frame allocator (`NetAlloc`), NACK bus (`NackBus`), and NACK allocator (`NackAlloc`), it extracts the event payload, forwards it to `engine_`, returns the `uint64_t` result bitmask, immediately recycles the wire frame back to `net_pool_`, and exposes the structural hooks (`drain_all_parking_lots`, `run_liveness_audit`, `purge_all_parking_lots`) for causal ordering and NACK recovery.

## 2. Data Structures, Memory Layout & Alignment

### Forward Declarations
- `template <typename T> struct wire_frame;`

### `causal_ingress_router` Class
```cpp
template <
    typename EventType,
    size_t ParkingLotCapacity,
    typename Engine,
    typename NetAlloc,
    typename NackBus,
    typename NackAlloc
>
class alignas(64) causal_ingress_router
```
- **Alignment:** `alignas(64)` cache-line alignment.
- **Private Members:**
  - `uint16_t node_id_`
  - `Engine& engine_`
  - `NetAlloc& net_pool_`
  - `NackBus& nack_bus_`
  - `NackAlloc& nack_pool_`

## 3. Algorithms, Concurrency & Invariants
1. **Frame Routing (`on_raw_frame`):**
   - Checks `frame != nullptr` (`SL_EXPECT_TRUE`). Returns `0` if null.
   - Uses `if constexpr (requires { frame->payload; })` to pass `&(frame->payload)` to `engine_.process(...)`; otherwise casts `reinterpret_cast<const EventType*>(frame)`.
   - Captures the `uint64_t` bitmask returned by `engine_.process(...)`.
   - Immediately recycles the frame via `net_pool_.free(frame)` and returns `mask`.
2. **Parking-Lot & Liveness Hooks:**
   - `drain_all_parking_lots(uint64_t)`, `run_liveness_audit()`, and `purge_all_parking_lots()` are currently stubbed no-ops (`return 0` / empty body) in this header.

## 4. Public API & Signatures
- `causal_ingress_router(uint16_t node_id, Engine& engine, NetAlloc& net_pool, NackBus& nack_bus, NackAlloc& nack_pool)`
- `SLAB_FORCE_INLINE uint64_t on_raw_frame(mesh::wire_frame<EventType>* frame) noexcept`
- `SLAB_FORCE_INLINE size_t drain_all_parking_lots(uint64_t /* anomaly_mask */) noexcept`
- `SLAB_HOT void run_liveness_audit() noexcept`
- `SLAB_COLD void purge_all_parking_lots() noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
