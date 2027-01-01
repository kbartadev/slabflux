# SlabFlux Pipeline: Signature Router ([`slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp))

## 1. Architectural Overview
Handlers may define various callback conventions for their `on()` methods—accepting `Event&`, `const Event&`, `Event*`, or `const Event*`, with or without `Ctx&`, and returning `void` or `bool`. Supporting these conventions through `std::function`, `std::variant`, or virtual interfaces introduces indirect-call overhead, vtable pointer chasing, and runtime type checks on every dispatched event.

`signature_router` (`slabflux::core`) uses compile-time SFINAE probing (`std::void_t`) to detect the exact `on()` signature implemented by a handler and resolves it into a direct, branchless `signature_invoke()` call. Sitting between `dispatch_unroller` and user-defined handler/strategy logic, it maps the physical memory pointer of the network event into the exact memory-safe typed reference or pointer expected by the handler without relying on virtual function tables, translating `void` returns into continue (`false`) and `bool` returns into halt/continue control flow.

## 2. Compile-Time Implementation Directives
- **SFINAE Probing**: Uses `std::void_t` to probe handler classes at compile time. It identifies the most restrictive valid signature (e.g., checking for `has_on_cref_ctx_bool`).
- **Branchless Invocation**: Once the correct signature is identified at compile-time, it hard-codes the type-cast and invocation, eliminating runtime signature checking.

## 3. Pipeline Integration
Sits between the `dispatch_unroller` and the user's business logic. It securely casts the physical memory pointer of the event to the typed reference expected by the Strategy's `on()` method.

## API & Symbols Reference
- `struct has_on_ref_ctx_void`
- `struct has_on_ref_ctx_bool`
- `struct has_on_cref_ctx_void`
- `struct has_on_ptr_void`
- `struct has_on_ptr_bool`
- `struct has_on_cptr_void`
- `struct has_on_cptr_bool`
- `struct has_on_ref_void`
- `struct has_on_ref_bool`
- `struct has_on_cref_void`
- `struct has_on_cref_bool`
- `using Base`
- `using Ctx`
- `signature_invoke()`
- `constexpr()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
