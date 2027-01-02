# SlabFlux Core: Runtime Domain ([`runtime_domain.hpp`](../../../include/slabflux/core/runtime_domain.hpp))

## 1. Architectural Overview
Allocating heterogeneous event objects on the general-purpose heap causes memory fragmentation, allocator lock contention, and poor cache locality. Conversely, looking up per-type object pools at runtime via hash maps or `std::type_index` introduces pointer chasing, hashing overhead, and branch mispredictions on the hot path.

`slabflux::core::runtime_domain_base<Capacity, Events...>` (and its 1024-slot alias `runtime_domain<Events...>`) in Layer 9 groups one homogeneous `slabflux::core::pool<Event, Capacity>` per event type inside a `std::tuple`. Lookups in `make<Event>`, `get_pool<Event>`, and `release<Event>` resolve at compile time via `std::get` with zero runtime branching.

## 2. Data Structures, Memory Layout & Alignment
```cpp
template<std::size_t Capacity, typename... Events>
class runtime_domain_base {
    std::tuple<pool<Events, Capacity>...> pools_;
public:
    runtime_domain_base() = default;
    ...
};

template<typename... Events>
using runtime_domain = runtime_domain_base<1024, Events...>;
```

- `pools_`: A `std::tuple` containing one `slabflux::core::pool<Event, Capacity>` instance per type in `Events...`.
- `runtime_domain<Events...>`: Convenience alias fixing `Capacity = 1024` slots per event type.
- Memory layout, cache-line alignment, and concurrency characteristics of each underlying pool are governed by `slabflux::core::pool`.

## 3. Algorithms, Concurrency & Invariants
- **O(1) Type-Indexed Lookup**: Every method (`make`, `get_pool`, `release`) uses `std::get<pool<Event, Capacity>>(pools_)` to select the target pool at compile time.
- **Compile-Time Type Enforcement**: Attempting to call `make<Event>`, `get_pool<Event>`, or `release<Event>` for an `Event` type not present in `Events...` (or appearing multiple times in `Events...`) fails to compile at `std::get`.
- **Lifecycle Delegation**:
  - `make<Event>(args...)` forwards `args...` to `p.make(...)` on the corresponding pool.
  - `release<Event>(ev)` returns `ev` to `p.release(ev)` on the corresponding pool.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    template<std::size_t Capacity, typename... Events>
    class runtime_domain_base {
    public:
        runtime_domain_base() = default;

        template<typename Event, typename... Args>
        [[nodiscard]] auto make(Args&&... args);

        template<typename Event>
        pool<Event, Capacity>& get_pool();

        template<typename Event>
        void release(Event* ev);
    };

    template<typename... Events>
    using runtime_domain = runtime_domain_base<1024, Events...>;
}
```

- `make<Event>(args...)`: Annotated `[[nodiscard]]`. Constructs/allocates an `Event` from `pool<Event, Capacity>` and returns the pool's handle/pointer type.
- `get_pool<Event>()`: Returns a mutable reference to `pool<Event, Capacity>`.
- `release<Event>(ev)`: Releases `ev` back to `pool<Event, Capacity>`.

## 5. Internal Dependencies
- [`slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
