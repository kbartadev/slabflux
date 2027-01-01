# Foundation: dispatch_unroller.hpp

**Header:** [`include/slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)

## 1. Theoretical & Hardware Foundation
Virtual dispatch and runtime handler registration tables introduce indirect branch mispredictions and prevent cross-handler inlining. `dispatch_unroller.hpp` flattens the entire event-to-handler dispatch matrix into a statically unrolled sequence of direct, `SLAB_FORCE_INLINE` calls:
- **Static Topological Unrolling:** `pipeline<Handlers...>` stores handlers in a `std::tuple<Handlers...>` and computes the sorted `handler_list` (`topo_sort_t<unique_t<concat_t<handler_dag_t<Handlers>...>>>`) and `E_DAG` (`event_dag_t<BaseE>`) at compile time. `unroll_pipeline_handlers` and `unroll_event_dag` recursively iterate over these type lists via `if constexpr`, allowing the compiler to inline every handler body into a single linear instruction stream.
- **SFINAE / Concept Compatibility Shielding:** Before instantiating `try_invoke_exact<H, EBase>`, `unroll_event_dag` checks `is_handler_compatible<H, EBase, VaultInstance, ExpandedContexts>::value`. This shields unconstrained handler templates from premature instantiation on incompatible base event types.
- **Context Vault & Ephemeral Contexts:** `extract_ctx<Vault, Ctx>` uses C++20 `requires` expressions to retrieve contexts via `vault.get<Ctx>()`, `vault.get_derived<Ctx>()`, or `static_cast<Ctx&>(vault)`. Calling `dispatch(ev)` without a vault automatically synthesizes an ephemeral `context_vault` (`make_vault_t<AllContexts>`) when `AllContexts` is non-empty, or passes `std::nullptr_t` otherwise.
- **Halt Propagation & Phase Filtering:** Each handler `H` is gated by `phase_filter<H>::template accept<Phase>()`. Inside `try_invoke_exact`, a `bool`-returning `on(...)` overload sets `halted = true` when it returns `true`, short-circuiting both remaining contexts in the fold expression and subsequent handlers in `unroll_pipeline_handlers`.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)
- **Dependencies:** [`hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp), [`phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp), [`signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp), [`context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp).
- **Verified Symbols & Invariants:**
  - `slabflux::core::unwrap_event_type<T>`, `vault_maker<List>`, `make_vault_t<List>`, `expand_typelist_ancestors<List>`, `expand_typelist_ancestors_t<List>`
  - `slabflux::core::extract_ctx<Vault, Ctx>(Vault& vault)`
  - `slabflux::core::is_handler_compatible<H, EBase, VaultInstance, CtxList>`
  - `slabflux::core::unroll_event_dag<...>`, `try_invoke_exact<...>`, `unroll_pipeline_handlers<...>`, `unroll_pipeline<...>`
  - `slabflux::core::pipeline<Handlers...>` — `alignas(sizeof(void*))` class with `get<H>()`, `dispatch(Event&& ev) noexcept`, `dispatch(Vault& vault, Event&& ev) noexcept`, and CTAD deduction guide `pipeline(Handlers&...) -> pipeline<Handlers&...>`.

## 3. References
1. **Veldhuizen, T.** (1995). *Expression Templates*. C++ Report. (Loop unrolling via template metaprogramming).
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*. (Instruction cache locality and branch misprediction mitigation).
