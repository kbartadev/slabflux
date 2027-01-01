# Foundation: runtime_domain.hpp

**Header:** [`include/slabflux/core/runtime_domain.hpp`](../../../include/slabflux/core/runtime_domain.hpp)

## 1. Theoretical & Hardware Foundation

A runtime domain partitions object storage by concrete event type at compile time so that allocation, lookup, and reclamation remain O(1) without dynamic dispatch or type-erased heap containers:

- **Compile-Time Type-Indexed Pool Tuple:** Representing the domain's storage as `std::tuple<pool<Events, Capacity>...>` allows `std::get<pool<Event, Capacity>>` to resolve the exact pool for any `Event` type statically at compile time, with zero runtime map lookups or virtual calls.
- **Deterministic Pre-Allocated Capacity:** Each event type owns an independent fixed-capacity `pool<Event, Capacity>`, isolating memory budgets per event type and eliminating cross-type fragmentation.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/runtime_domain.hpp`](../../../include/slabflux/core/runtime_domain.hpp)
- **Primary Template:** `slabflux::core::runtime_domain_base<std::size_t Capacity, typename... Events>`
  - **Storage:** `std::tuple<pool<Events, Capacity>...> pools_;` (backed by `slabflux/core/pool.hpp`).
  - **`make<Event>(Args&&... args)`:** Forwards arguments to `std::get<pool<Event, Capacity>>(pools_).make(...)` and returns the constructed handle/pointer.
  - **`get_pool<Event>()`:** Returns a reference to `pool<Event, Capacity>&`.
  - **`release<Event>(Event* ev)`:** Returns `ev` to `std::get<pool<Event, Capacity>>(pools_).release(ev)`.
- **Default Alias:** `template<typename... Events> using runtime_domain = runtime_domain_base<1024, Events...>;` (1024 slots per event type).

## 3. References

1. Fowler, Martin. *Patterns of Enterprise Application Architecture*, Addison-Wesley, 2002.
2. Vernon, Vaughn. *Implementing Domain-Driven Design*, Addison-Wesley, 2013.
