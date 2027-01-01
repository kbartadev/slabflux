# Blueprint: runtime_domain.hpp

**Header:** [`include/slabflux/core/runtime_domain.hpp`](../../../include/slabflux/core/runtime_domain.hpp)

## 1. Architectural Role
Acts as the Layer 9 typed memory domain for a fixed set of event types, bundling one `pool<Event, Capacity>` per event type into a single tuple-backed container for allocation, pool lookup, and reclamation.

## 2. Core Components & API Quick-Reference
- **Class `runtime_domain_base<Capacity, Events...>`** (`namespace slabflux::core`):
  - Internal storage: `std::tuple<pool<Events, Capacity>...> pools_;`
  - `template<typename Event, typename... Args> [[nodiscard]] auto make(Args&&... args)` — Constructs an `Event` in `std::get<pool<Event, Capacity>>(pools_)` via `p.make(...)`.
  - `template<typename Event> pool<Event, Capacity>& get_pool()` — Returns a reference to the typed `pool<Event, Capacity>`.
  - `template<typename Event> void release(Event* ev)` — Returns `ev` to its corresponding `pool<Event, Capacity>`.
- **Default Alias**:
  - `template<typename... Events> using runtime_domain = runtime_domain_base<1024, Events...>;`

## 3. Integration & Constraints
- **Compile-Time Event Registry**: Every `Event` passed to `make<Event>()`, `get_pool<Event>()`, or `release<Event>()` must be a unique member of `Events...` (resolved via `std::get<pool<Event, Capacity>>`).
- **Underlying Pool Semantics**: Each slot pool is `pool<Event, Capacity>` (alias for `mpmc_pool<Event, Capacity>`), inheriting its O(1) bounded capacity and 64-byte alignment.
- **Header**: [`include/slabflux/core/runtime_domain.hpp`](../../../include/slabflux/core/runtime_domain.hpp)
- **Related Blueprints**: [pool.hpp](blueprint_pool.md)
