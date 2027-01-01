# SlabFlux CORE: Router ([`slabflux/core/router.hpp`](../../../include/slabflux/core/router.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Higher-level components and compile-time dispatch code often reference cluster routing primitives (`cluster`, `router`, `bind_route`) even in builds or single-node configurations where full network routing is stubbed or compiled out. Without a zero-overhead placeholder header, callers would require `#ifdef` guards or incur unnecessary runtime state and call overhead.
- **What It Is For & Where It Fits:** `slabflux/core/router.hpp` provides the minimal, stateless compile-time placeholder types (`cluster`, `router`) and `bind_route` factory in `slabflux::core`. All `cluster::send` and `bind_route` calls are side-effect-free no-ops that optimize away completely. Engineers rely on it as the lightweight interface boundary when routing is disabled or stubbed.

## 1. Architectural Overview
`slabflux::core` provides a minimal, compile-time placeholder routing interface in `router.hpp`, defining the `cluster` handle, `router` tag type, and `bind_route` factory function. It allows higher-level components to reference routing primitives with zero runtime overhead when routing is stubbed or compiled out.

## 2. Data Structures, Memory Layout & Alignment
- `struct cluster`: Empty struct (`sizeof(cluster) == 1`) exposing a templated no-op `send` method.
- `struct router`: Empty marker/placeholder struct (`sizeof(router) == 1`).

No explicit alignment attributes, atomic members, or `static_assert` constraints are present.

## 3. Algorithms, Concurrency & Invariants
- `cluster::send<E = void, Args...>(Args&&...)` accepts arbitrary arguments by forwarding reference and performs no operation.
- `bind_route<E = void, Args...>(Args&&...)` is an `inline` variadic template function that ignores its arguments and returns a default-constructed `cluster{}`.
- All operations are stateless, side-effect-free, and trivially thread-safe.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    struct cluster {
        template<typename E = void, typename... Args>
        void send(Args&&...) {}
    };

    struct router {};

    template<typename E = void, typename... Args>
    inline cluster bind_route(Args&&...) { return cluster{}; }
}
```

## 5. Internal Dependencies
- [`slabflux/core/router.hpp`](../../../include/slabflux/core/router.hpp) (self-include guarded by `#pragma once`)
