# Blueprint: dispatch_unroller.hpp

**Header:** [`include/slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)

## 1. Architectural Role
`dispatch_unroller.hpp` implements the compile-time event-to-handler dispatch engine for `slabflux::core`. It eliminates virtual dispatch and runtime handler lookup by topologically sorting the handler DAG, expanding each event's ancestor DAG, and unrolling compatible handler/context invocations into `SLAB_FORCE_INLINE` fold expressions.

## 2. Core Components & API Quick-Reference
All symbols live in `namespace slabflux::core`:

- **Type & Context Helpers**:
  - `unwrap_event_type<T>` — Unwraps pointer/smart-pointer event types (`*std::declval<T&>()`) to the underlying value type.
  - `vault_maker<List>` / `make_vault_t<List>` — Generates `context_vault<Ctxs...>` from a `typelist<Ctxs...>`.
  - `expand_typelist_ancestors<List>` / `expand_typelist_ancestors_t<List>` — Expands `ancestors_t<Ts>...` into a deduplicated `typelist`.
  - `extract_ctx<Vault, Ctx>(Vault& vault)` — `SLAB_FORCE_INLINE` extractor constrained by C++20 `requires` to use `vault.template get<Ctx>()`, `vault.template get_derived<Ctx>()`, or `static_cast<Ctx&>(vault)`.
- **SFINAE / Concept Compatibility & Unrolling**:
  - `is_handler_compatible<H, EBase, VaultInstance, CtxList>` — Compile-time check (`has_ctx_match || has_free_match`) across `has_on_{ref,cref}_{ctx_,}{bool,void}` and `has_on_{ptr,cptr}_{bool,void}` traits.
  - `try_invoke_exact<H, EBase>(HandlerInstance&, EventInstance&, VaultInstance&, typelist<Ctxs...>, bool& halted)` — Fold-expression invocation over matching contexts, falling back to context-free (`void`) signatures; sets `halted = true` when a `bool`-returning handler returns `true`.
  - `unroll_event_dag<IE, NE, H, EventDag, AllContexts>(...)` — Walks `EventDag` in order, invoking `try_invoke_exact` only when `is_handler_compatible` is true.
  - `unroll_pipeline_handlers<IH, NH, HandlerList, EventDag, AllContexts, Phase>(...)` — Filters handlers via `phase_filter<H>::template accept<Phase>()` and short-circuits on `halted`.
  - `unroll_pipeline<HandlerList, EventDag, AllContexts, Phase>(...)` — Entry point initializing `halted = false`.
- **`pipeline<Handlers...>`** (`alignas(sizeof(void*))`):
  - `explicit constexpr pipeline(Handlers... hs) noexcept`
  - `template <typename H> SLAB_FORCE_INLINE H& get() noexcept` — Extracts handler by exact type or base class from `std::tuple<Handlers...>`.
  - `template <typename Event> SLAB_HOT void dispatch(Event&& ev) noexcept` — Derives `AllContexts` from `event_dag_t<BaseE>`; constructs an ephemeral `make_vault_t<AllContexts>` if non-empty, otherwise passes `std::nullptr_t`.
  - `template <typename Vault, typename Event> SLAB_HOT void dispatch(Vault& vault, Event&& ev) noexcept` — Dispatches using a caller-supplied vault.
  - CTAD guide: `template<typename... Handlers> pipeline(Handlers&...) -> pipeline<Handlers&...>;`

## 3. Integration & Constraints
- **Noexcept Hot Path**: `dispatch`, `unroll_pipeline`, `unroll_event_dag`, and `try_invoke_exact` are all `noexcept` and `SLAB_FORCE_INLINE` / `SLAB_HOT`.
- **Topological Ordering**: `dispatch_impl` computes `topo_sort_t<unique_t<concat_t<handler_dag_t<...>...>>>` at instantiation time, allowing trait specializations later in the translation unit.
- **Event Forms**: Handles value/reference events, raw pointers (`std::is_pointer_v<E>`), and dereferenceable smart pointers (`requires { *ev; }`).
- **Header & Sibling Docs**:
  - [`include/slabflux/pipeline/dispatch_unroller.hpp`](../../../include/slabflux/pipeline/dispatch_unroller.hpp)
  - Sibling doc: [dispatch_unroller.md](dispatch_unroller.md)
