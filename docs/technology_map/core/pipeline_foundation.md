# Foundation: Cartesian Dispatch Pipeline ([`slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp))

## 1. Theoretical & Hardware Foundation
Dynamic event dispatchers typically rely on virtual function tables, type-erased callbacks, or runtime hash-map lookups, which introduce indirect branches and instruction-cache misses. `slabflux::core::pipeline` eliminates runtime dispatch tables by resolving the handler-to-event-to-context matrix at compile time:

- **Compile-Time DAG & Topological Unrolling**: Handler types are expanded and topologically sorted (`topo_sort_t`) at compile time, while each dispatched event type expands into its event inheritance/type DAG (`event_dag_t`) and derived context list (`derive_context_list_t`).
- **C++20 Concept & Constraint Filtering**: `is_handler_compatible` and `try_invoke_exact` use `if constexpr` and C++20 `requires` expressions alongside signature traits (`has_on_ref_ctx_bool`, `has_on_cref_ctx_bool`, `has_on_ptr_bool`, etc.) to bind only compatible `(Handler, Event, Context)` combinations and omit non-matching handlers from the generated call graph.
- **Inlined Execution Stream**: Dispatch helpers are annotated with `SLAB_FORCE_INLINE` and `SLAB_HOT`, allowing the compiler to inline and flatten the static dispatch chain without virtual calls.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp) (unifying integration header forwarding to [`include/slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp))
- **Integrated Pipeline Modules**:
  - `slabflux/pipeline/typelist_algebra.hpp`
  - `slabflux/pipeline/ancestor_expansion.hpp`
  - `slabflux/pipeline/inverse_priority.hpp`
  - `slabflux/pipeline/phase_engine.hpp`
  - `slabflux/pipeline/context_vault.hpp`
  - `slabflux/pipeline/signature_router.hpp`
  - `slabflux/pipeline/dispatch_unroller.hpp`
- **Verified Symbols & Invariants**:
  - `slabflux::core::pipeline<Handlers...>`: stores `std::tuple<Handlers...> handlers_` with CTAD deduction guide `pipeline(Handlers&...) -> pipeline<Handlers&...>`.
  - `dispatch(Event&& ev)` and `dispatch(Vault& vault, Event&& ev)` (`SLAB_HOT`): resolve `event_dag_t` and `derive_context_list_t`, constructing an ephemeral `context_vault` (`make_vault_t<AllContexts>`) when contexts are present.
  - `unroll_pipeline`, `unroll_pipeline_handlers`, `unroll_event_dag`, `try_invoke_exact`, and `is_handler_compatible`: compile-time recursive unrollers with short-circuiting via `halted`.

## 3. References
1. **Alexandrescu, A.** (2001). *Modern C++ Design: Generic Programming and Design Patterns Applied*. Addison-Wesley.
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*.
