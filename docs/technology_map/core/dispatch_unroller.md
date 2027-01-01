# SlabFlux Pipeline: Dispatch Unroller ([`slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp))

## 1. Architectural Justification
Routing events through runtime polymorphism (`virtual` functions, `std::function`, or `dynamic_cast`) introduces indirect-branch mispredictions, blocks cross-handler compiler inlining, and degrades instruction-cache locality on low-latency paths. `dispatch_unroller.hpp` serves as the compile-time execution engine behind `pipeline::dispatch()` in `slabflux::core`, combining topological handler sorting, `phase_engine` filtering, `signature_router` overload resolution, and `context_vault` extraction into unrolled C++ fold expressions. This forces the compiler to expand multi-handler event DAGs into a flat, inline instruction sequence, achieving absolute O(1) latency bounds.

## 2. Compile-Time Implementation Directives
- **Fold Expressions**: Leverages generic lambdas and C++ fold expressions `( ..., func() )` over `std::index_sequence`. 
- **Forced Inlining**: Forces the compiler to inline all handler calls, allowing the optimizer to interleave instruction pipelines across multiple handlers without `call` or `ret` overhead.

## 3. Pipeline Integration
It is the execution heart of the `pipeline::dispatch()` method. It iterates over the topologically sorted handler typelist and invokes `try_one_event`, immediately halting execution if a handler consumes the event and requests a halt.

## API & Symbols Reference
- `struct unwrap_event_type`
- `struct vault_maker`
- `struct expand_typelist_ancestors`
- `struct is_handler_compatible`
- `using make_vault_t`
- `using expand_typelist_ancestors_t`
- `using EBase`
- `using ExpandedContexts`
- `using H`
- `using handler_list`
- `using BaseE`
- `using E_DAG`
- `using AllContexts`
- `unroll_event_dag()`
- `constexpr()`
- `try_invoke_exact()`
- `unroll_pipeline_handlers()`
- `unroll_pipeline()`
- `get_handler_impl()`
- `dispatch_impl()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
- [`slabflux/pipeline/phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)
- [`slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)
- [`slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)
