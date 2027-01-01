# Foundation: Runtime Domain ([`slabflux/core/runtime_domain.hpp`](../../../include/slabflux/core/runtime_domain.hpp))

## 1. Theoretical & Hardware Foundation
Allocating heterogeneous event types from a shared general-purpose heap fragments memory and scatters objects across disparate cache lines. `runtime_domain_base` provides compile-time type-segregated object pooling:

- **Homogeneous Per-Type Pools**: Stores a `std::tuple<pool<Events, Capacity>...>` where each registered event type owns a dedicated, fixed-capacity `slabflux::core::pool<Event, Capacity>`. Homogeneous slot sizing eliminates per-object allocator headers and external fragmentation.
- **Compile-Time Type Safety**: `make<Event>()`, `get_pool<Event>()`, and `release<Event>(Event*)` index into `pools_` using `std::get<pool<Event, Capacity>>(pools_)`. Attempting to allocate or release an unregistered `Event` type is rejected at compile time by `std::get` type lookup.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/runtime_domain.hpp`](../../../include/slabflux/core/runtime_domain.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::runtime_domain_base<Capacity, Events...>`: owns `std::tuple<pool<Events, Capacity>...> pools_`.
  - `make<Event, Args...>(Args&&...)`: forwards arguments to `pool<Event, Capacity>::make(...)`.
  - `get_pool<Event>()`: returns `pool<Event, Capacity>&`.
  - `release<Event>(Event*)`: returns an event instance to `pool<Event, Capacity>::release(...)`.
  - `slabflux::core::runtime_domain<Events...>`: alias for `runtime_domain_base<1024, Events...>`.

## 3. References
1. **Bonwick, J.** (1994). *The Slab Allocator: An Object-Caching Kernel Memory Allocator*. USENIX Summer.
2. **Berger, E. D., McKinley, K. S., Blumofe, R. D., & Wilson, P. R.** (2000). *Hoard: A Scalable Memory Allocator for Multithreaded Applications*. ASPLOS.
