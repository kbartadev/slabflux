# Blueprint: conduit.hpp

**Header:** [`include/slabflux/core/conduit.hpp`](../../../include/slabflux/core/conduit.hpp)

## 1. Architectural Role
Defines the `Conduit` C++20 concept and unified `conduit` alias used across the SlabFlux transport layer, ensuring all SPSC and MPMC ring implementations expose a consistent lock-free ingress/egress contract without OS context switches.

## 2. Core Components & API Quick-Reference

- **Included Implementations**:
  - `slabflux/core/spsc_conduit.hpp`
  - `slabflux/core/spsc_ring_conduit.hpp`
  - `slabflux/core/mpmc_conduit.hpp`
- **`template <typename C, typename T> concept Conduit`**:
  - **Ingress**:
    - `{ c.push(item) } -> std::convertible_to<bool>` — Blocking spin-wait push.
    - `{ c.try_push(item) } -> std::convertible_to<bool>` — Non-blocking push.
    - `{ c.on_raw_frame(item, res) } -> std::convertible_to<bool>` — Direct ingress hook.
  - **Egress**:
    - `{ c.pop() } -> std::same_as<T>` — Blocking pop returning `T`.
    - `{ c.try_pop(out) } -> std::convertible_to<bool>` — Non-blocking pop into `T& out`.
    - `{ c.pop_batch(batch, count) } -> std::convertible_to<size_t>` — Batch drain into `T* batch`.
- **Primary Alias**:
  - `template <typename T, std::size_t Capacity, std::size_t NumLanes = 1> using conduit = mpmc_conduit<T, Capacity, NumLanes>;`

## 3. Integration & Constraints
- **Bounded Capacity**: Conduits enforce fixed compile-time capacity; `try_push` returns `false` when saturated so producers can apply explicit backpressure or drop policies.
- **Default Safety**: `conduit<T, Capacity, NumLanes>` defaults to `mpmc_conduit` with `NumLanes = 1` for multi-producer/multi-consumer safety.
- **Header**: [`include/slabflux/core/conduit.hpp`](../../../include/slabflux/core/conduit.hpp)
