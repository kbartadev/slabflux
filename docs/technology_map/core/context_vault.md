# SlabFlux Core: Context Vault ([`context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp))

> **Header status:** [`include/slabflux/core/context_vault.hpp`](../../../include/slabflux/core/context_vault.hpp) is currently an empty (0-byte) placeholder. The full implementation lives in [`include/slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp) under `namespace slabflux::core` (and is aliased into `namespace slabflux` via `using core::context_vault;`).

## 1. Architectural Overview
Passing shared state through an event pipeline via `std::any`, `void*` type erasure, hash maps, or `thread_local` lookups introduces heap allocation, indirection, and runtime lookup overhead on every dispatched event. `context_vault.hpp` eliminates this overhead by providing compile-time event-to-context association traits (`REGISTER_CONTEXT`, `context_association`, `derive_context_list_t`) alongside a 64-byte cache-aligned, non-type-erased storage container (`context_vault<Ctxs...>`) for pipeline dispatchers. Upstream `pipeline` and `dispatch_unroller` code uses it to resolve and inject typed context references (`get<Ctx>()`, `get_derived<TargetCtx>()`) into `on(...)` handlers in `O(1)` without heap allocation, virtual dispatch, or thread-local lookups.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename... Ctxs> struct context_vault`
Stores all context instances contiguously in a 64-byte cache-aligned tuple:
- `alignas(64) std::tuple<Ctxs...> storage_`: Non-erased, compile-time layout of all registered context types.

### Trait & Helper Types
- `slabflux::DummyContext`: Empty placeholder context struct.
- `slabflux::reflection::context_association<T>`: Default trait with `using context_type = ::slabflux::core::typelist<>;` and `static constexpr bool has_context = false;`.
- `slabflux::core::context_association<Event>`: Forwards to `reflection::context_association<Event>` unless specialized via `REGISTER_CONTEXT(EventType, ...)`.
- `slabflux::core::derive_context_list<EventDag>` / `derive_context_list_t<EventDag>`: Concatenates `context_association<Es>::context_type...` across a `typelist<Es...>` and deduplicates via `unique_t`.

## 3. Algorithms, Concurrency & Invariants
- **Exact Context Lookup (`get<Ctx>()`):** Constrained by `requires (std::is_same_v<Ctx, Ctxs> || ...)`, returning `std::get<Ctx>(storage_)` at compile-time offset.
- **Derived/Base Context Lookup (`get_derived<TargetCtx>()`):** Constrained by `requires ((std::is_base_of_v<TargetCtx, Ctxs> || std::is_same_v<TargetCtx, Ctxs>) || ...)`; folds over `std::index_sequence_for<Ctxs...>` using `list_at_t` to locate the first matching or derived element and return `static_cast<TargetCtx&>(...)`.
- **Reset (`clear_all()`):** Assigns `storage_ = std::tuple<Ctxs...>{};` (`constexpr noexcept`).
- **Dispatcher Hook (`get_context_from_vault<EventBase, Ctx, Vault>`):** Invokes `vault.template get<Ctx>()` (thread-local fallback is noted in source comments as unimplemented).

## 4. Public API & Usage

```cpp
#define REGISTER_CONTEXT(EventType, ...) ...

namespace slabflux::core {

template <typename Event>
inline constexpr bool has_context_v = context_association<Event>::has_context;

template <typename... Ctxs>
struct context_vault {
    alignas(64) std::tuple<Ctxs...> storage_;

    constexpr context_vault() noexcept = default;

    template <typename Ctx>
    requires (std::is_same_v<Ctx, Ctxs> || ...)
    Ctx& get() noexcept;

    template <typename Ctx>
    requires (std::is_same_v<Ctx, Ctxs> || ...)
    const Ctx& get() const noexcept;

    constexpr void clear_all() noexcept;

    template <typename TargetCtx>
    requires ((std::is_base_of_v<TargetCtx, Ctxs> || std::is_same_v<TargetCtx, Ctxs>) || ...)
    TargetCtx& get_derived() noexcept;
};

template <typename EventDag>
using derive_context_list_t = typename derive_context_list<EventDag>::type;

template <typename EventBase, typename Ctx, typename Vault>
Ctx& get_context_from_vault(Vault& vault) noexcept;

} // namespace slabflux::core
```

## 5. Linked Headers & Related Docs
- **Header**: [`include/slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp) (empty placeholder: [`include/slabflux/core/context_vault.hpp`](../../../include/slabflux/core/context_vault.hpp))
- **Internal Dependencies**: [`include/slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp), `<type_traits>`, `<tuple>`, `<cstddef>`, `<utility>`
- **Related Docs**: [core.index.md](./core.index.md)
